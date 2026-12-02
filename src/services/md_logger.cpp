// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/scope/scope_exit.hpp>
#include <spd_logger/logging.h>

// Keep C stdio declarations visible before module imports (GCC 16 optimizer workaround).
#include <cstdio>

module nom.services;

import std;
import nom.core;

namespace nom
{
    std::expected<void, std::string> md_logger_config::validate() const
    {
        if (const auto valid = store.validate(); !valid)
            return std::unexpected("/store" + valid.error());
        if (*flush_records == 0 || *flush_records > std::numeric_limits<std::size_t>::max() || *flush_ms == 0 ||
            *flush_ms > 60000)
            return std::unexpected("MD logger requires positive flush_records and flush_ms 1..60000");
        return {};
    }

    const md_logger_config& checked(const md_logger_config& config)
    {
        if (const auto valid = config.validate(); !valid)
            throw std::invalid_argument(valid.error());
        return config;
    }

    md_logger::md_logger(const md_logger_config& config)
        : config_(checked(config)), store_(std::in_place, config_.store), folder_(store_->folder()),
          meta_folder_(store_->meta_folder())
    {
        pending_buffer_.reserve(static_cast<std::size_t>(*config_.flush_records));
        buffer_.reserve(static_cast<std::size_t>(*config_.flush_records));
        flush_buffer_.reserve(static_cast<std::size_t>(*config_.flush_records));
        worker_ = std::jthread([this](std::stop_token token) { run_queue(std::move(token)); });
        stop_token_ = worker_.get_stop_token();
    }

    md_logger::~md_logger() noexcept
    {
        try
        {
            stop();
        }
        catch (...)
        {
            // Wake the stop-aware wait; jthread joins before the worker's state is destroyed.
            worker_.request_stop();
            LERROR("MD logger cleanup failed; pending data may be lost");
        }
    }

    bool md_logger::log(const event::market_data& event)
    {
        message msg{event.received_at, std::string(event.payload)};
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (lock.owns_lock())
        {
            if (stop_token_.stop_requested() || failure_)
                return false;
            move_pending_buffer_to_buffer();
            buffer_.emplace_back(std::move(msg));
            ++stats_.queued_messages;
            const bool notify = buffer_.size() >= *config_.flush_records;
            lock.unlock();
            if (notify)
                buffer_cond_.notify_one();
        }
        else
        {
            pending_buffer_.emplace_back(std::move(msg));
        }
        return true;
    }

    void md_logger::move_pending_buffer_to_buffer()
    {
        const size_t pending_buffer_size = pending_buffer_.size();
        if (!pending_buffer_size)
            return;
        if (buffer_.empty())
            buffer_.swap(pending_buffer_);
        else
        {
            buffer_.append_range(pending_buffer_ | std::views::as_rvalue);
            pending_buffer_.clear();
        }
        stats_.queued_messages += pending_buffer_size;
    }

    bool md_logger::stop()
    {
        {
            std::lock_guard lock(mutex_);
            // Keep the writer behind this lock until the pending buffer has been transferred.
            move_pending_buffer_to_buffer();
            worker_.request_stop();
        }
        if (worker_.joinable())
            worker_.join();
        // Joining synchronizes the worker's final status; no diagnostic string copy is needed.
        return !failure_;
    }

    std::optional<std::string> md_logger::error() const
    {
        std::lock_guard lock(mutex_);
        return failure_;
    }

    md_logger_stats md_logger::stats() const
    {
        std::lock_guard lock(mutex_);
        return stats_;
    }

    const std::filesystem::path& md_logger::folder() const noexcept
    {
        return folder_;
    }

    const std::filesystem::path& md_logger::meta_folder() const noexcept
    {
        return meta_folder_;
    }

    void md_logger::flush()
    {
        std::uint64_t bytes = 0;
        std::string record;
        for (const auto& entry : flush_buffer_)
        {
            std::array<char, 21> timestamp;
            const auto converted =
                std::to_chars(timestamp.data(), timestamp.data() + timestamp.size() - 1, clock::ts(entry.received_at));
            *converted.ptr = ' ';
            record.assign(timestamp.data(), converted.ptr + 1);
            for (const char ch : entry.content)
                record.push_back(ch == '\r' || ch == '\n' ? ' ' : ch);
            record.push_back('\n');
            store_->write(entry.received_at, record);
            bytes += record.size();
        }
        store_->flush();
        LINFO("Written {} records ({} bytes) to {}", flush_buffer_.size(), bytes, folder().string());
        {
            std::lock_guard lock(mutex_);
            stats_.flushed_messages += flush_buffer_.size();
            stats_.flushed_bytes += bytes;
        }
        flush_buffer_.clear();
    }

    void md_logger::run_queue(std::stop_token stop_token) noexcept
    {
        try
        {
            const boost::scope::scope_exit release_store([this] { store_.reset(); });
            for (;;)
            {
                {
                    std::unique_lock lock(mutex_);
                    buffer_cond_.wait_for(lock,
                                          stop_token,
                                          std::chrono::milliseconds{static_cast<std::int64_t>(*config_.flush_ms)},
                                          [this] { return buffer_.size() >= *config_.flush_records; });
                    if (buffer_.empty())
                    {
                        if (stop_token.stop_requested())
                            break;
                        continue;
                    }
                    buffer_.swap(flush_buffer_);
                }
                // All filesystem work and serialization run outside the producer lock.
                flush();
            }
        }
        catch (const std::exception& failure)
        {
            std::lock_guard lock(mutex_);
            failure_ = failure.what();
        }
    }

} // namespace nom
