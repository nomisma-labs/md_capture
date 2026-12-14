// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/nlohmann_json.h>
#include <spd_logger/logging.h>

export module nom.md_capture:bin_md_sink;

import std;
import nom.app;
import nom.core;
import nom.md;
import :bin_md_logger;

export namespace nom
{
    template <typename Traits> class bin_md_sink
    {
        using relay = nom::relay<Traits>;

    public:
        void on_request(nom::event::app_start event)
        {
            md_logger_.emplace(cfg().md_logger);
            store_config();
            LINFO("Capture session folder: {}", md_logger_->folder().string());
            relay::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
            // Stop the producer before draining its accepted messages.
            relay::pass_request(this, event);
            if (!md_logger_)
                return;
            if (!md_logger_->stop())
            {
                LERROR("Capture finalization failed: {}", md_logger_->error().value_or("Unknown storage error"));
                relay::pass_response(this, nom::event::app_failed{});
            }
            const auto counts = md_logger_->stats();
            LINFO("Capture stopped: queued={}, flushed={}, bytes={}",
                  counts.queued_messages,
                  counts.flushed_messages,
                  counts.flushed_bytes);
        }

        void on_request(nom::event::app_health_check event)
        {
            if (md_logger_)
            {
                if (const auto failure = md_logger_->error())
                {
                    LERROR("MD logger failed: {}", *failure);
                    relay::pass_response(this, nom::event::app_failed{});
                }
            }
            relay::pass_request(this, event);
        }

        void on_response(const nom::event::market_data& event)
        {
            if (md_logger_ && md_logger_->log(event))
                return;
            LERROR("MD logger is stopped or failed; stopping capture");
            relay::pass_response(this, nom::event::app_failed{});
        }

    private:
        void store_config() const
        {
            const auto& directory = md_logger_->meta_folder();
            const auto temporary = directory / ".config.tmp";
            const auto config = nlohmann::json(nom::ctx(this).cfg()).dump(2);
            std::ofstream output;
            output.exceptions(std::ios::failbit | std::ios::badbit);
            output.open(temporary, std::ios::binary | std::ios::out | std::ios::noreplace);
            output << config << '\n';
            output.close();
            std::filesystem::rename(temporary, directory / "config.json");
        }

        const md_sink_config& cfg() const noexcept
        {
            return nom::ctx(this).cfg().md_sink;
        }
        std::optional<nom::bin_md_logger> md_logger_;
    };
} // namespace nom
