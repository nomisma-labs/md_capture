// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/endian/conversion.hpp>
#include <spd_logger/logging.h>

// Keep C stdio declarations visible before module imports (GCC 16 optimizer workaround).
#include <cstdio>

module nom.md_capture;

import std;
import nom.core;
import nom.md;

namespace nom
{
    const md_logger_config& checked_binary_config(const md_logger_config& config)
    {
        if (const auto valid = config.validate(); !valid)
            throw std::invalid_argument(valid.error());
        return config;
    }

    bin_md_logger::bin_md_logger(const md_logger_config& config)
        : config_(checked_binary_config(config)), store_(std::in_place, config_.store), folder_(store_->folder()),
          meta_folder_(store_->meta_folder())
    {
        buffer_.reserve(static_cast<std::size_t>(*config_.flush_records));
        flush_buffer_.reserve(static_cast<std::size_t>(*config_.flush_records));
        worker_ = std::jthread([this](std::stop_token token) { run_queue(std::move(token)); });
        stop_token_ = worker_.get_stop_token();
    }

    bin_md_logger::~bin_md_logger() noexcept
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

    bool bin_md_logger::log(const event::market_data& event)
    {
        // NMD1: signed Unix microseconds, payload size in bytes, then the complete WebSocket payload.
        if (event.payload.size() > std::numeric_limits<std::uint32_t>::max())
            throw std::length_error("Binary capture payload exceeds 32-bit length");
        message msg{event.recv_ts, {}};
        msg.record.reserve(16 + event.payload.size());
        msg.record.assign("NMD1");
        msg.record.resize(16);
        auto* header = reinterpret_cast<unsigned char*>(msg.record.data());
        boost::endian::store_little_s64(header + 4, clock::ts(event.recv_ts));
        boost::endian::store_little_u32(header + 12, static_cast<std::uint32_t>(event.payload.size()));
        msg.record.append(event.payload);

        std::unique_lock lock(mutex_);
        if (stop_token_.stop_requested() || failure_)
            return false;
        buffer_.emplace_back(std::move(msg));
        ++stats_.queued_messages;
        const bool notify = buffer_.size() == *config_.flush_records;
        lock.unlock();
        if (notify)
            buffer_cond_.notify_one();
        return true;
    }

    bool bin_md_logger::stop()
    {
        worker_.request_stop();
        if (worker_.joinable())
            worker_.join();
        // Joining synchronizes the worker's final status; no diagnostic string copy is needed.
        return !failure_;
    }

    std::optional<std::string> bin_md_logger::error() const
    {
        std::lock_guard lock(mutex_);
        return failure_;
    }

    md_logger_stats bin_md_logger::stats() const
    {
        std::lock_guard lock(mutex_);
        return stats_;
    }

    const std::filesystem::path& bin_md_logger::folder() const noexcept
    {
        return folder_;
    }

    const std::filesystem::path& bin_md_logger::meta_folder() const noexcept
    {
        return meta_folder_;
    }

    void bin_md_logger::flush()
    {
        std::uint64_t bytes = 0;
        for (const auto& entry : flush_buffer_)
        {
            store_->write(entry.received_at, entry.record);
            bytes += entry.record.size();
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

    void bin_md_logger::run_queue(std::stop_token stop_token) noexcept
    {
        try
        {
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
                // The writer performs all file I/O outside the queue lock.
                flush();
            }
        }
        catch (const std::exception& failure)
        {
            std::lock_guard lock(mutex_);
            failure_ = failure.what();
        }
        store_.reset();
    }

} // namespace nom
