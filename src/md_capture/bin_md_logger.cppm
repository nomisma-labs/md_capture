// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

// GCC 16 needs local fortified stdio declarations before importing nom.md.
#include <cstdio>

export module nom.md_capture:bin_md_logger;

import std;
import nom.core;
import nom.md;

export namespace nom
{
    class bin_md_logger
    {
    public:
        // Borrows config: it must remain unchanged and outlive the logger, including its worker.
        explicit bin_md_logger(const md_logger_config& config);
        ~bin_md_logger() noexcept;

        bin_md_logger(const bin_md_logger&) = delete;
        bin_md_logger& operator=(const bin_md_logger&) = delete;
        bin_md_logger(bin_md_logger&&) = delete;
        bin_md_logger& operator=(bin_md_logger&&) = delete;

        // The queued record owns its payload before log() returns.
        bool log(const event::market_data& event);
        // Stop the producer first. Call from one lifecycle owner, never from the writer thread.
        bool stop();
        std::optional<std::string> error() const;
        // Read all counters under the queue mutex.
        md_logger_stats stats() const;
        const std::filesystem::path& folder() const noexcept;
        const std::filesystem::path& meta_folder() const noexcept;

    private:
        struct message
        {
            clock::time_point received_at;
            std::string record;
        };

        void flush();
        void run_queue(std::stop_token stop_token) noexcept;

        const md_logger_config& config_;
        mutable std::mutex mutex_;
        std::condition_variable_any buffer_cond_;
        std::stop_token stop_token_;
        std::optional<std::string> failure_;
        md_logger_stats stats_;
        std::vector<message> buffer_;
        std::vector<message> flush_buffer_;
        std::optional<md_session_store> store_;
        const std::filesystem::path folder_;
        const std::filesystem::path meta_folder_;
        std::jthread worker_;
    };
} // namespace nom
