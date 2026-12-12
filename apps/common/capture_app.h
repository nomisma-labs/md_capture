// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

#include <json_config/config.h>

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.md;

namespace capture
{
    template <typename SubscriberConfig> struct app_config
    {
        nom::cfg_types::cfg_defaulted<nom::log_config> log;
        nom::cfg_types::cfg_defaulted<nom::app_control_config> app_control;
        SubscriberConfig md_subscriber;
        nom::md_sink_config md_sink;

        std::expected<void, std::string> validate() const
        {
            if (const auto result = log->validate(); !result)
                return std::unexpected("/log" + result.error());
            if (const auto result = app_control->validate(); !result)
                return std::unexpected("/app_control" + result.error());
            if (const auto result = md_subscriber.validate(); !result)
                return std::unexpected("/md_subscriber" + result.error());
            if (const auto result = md_sink.validate(); !result)
                return std::unexpected("/md_sink" + result.error());
            return {};
        }
    };

    template <typename Config, template <typename> class Subscriber>
    struct assembly : nom::assembly<assembly<Config, Subscriber>,
                                    nom::config_owner,
                                    nom::asio_service,
                                    nom::app_control,
                                    nom::md_sink,
                                    Subscriber>
    {
        using config = Config;

        struct custom_traits : nom::event_suppressors
        {
            using suppressed_requests =
                nom::type_list<nom::event::app_start, nom::event::app_stop, nom::event::app_health_check>;
        };
    };

    template <typename Config, template <typename> class Subscriber>
    int run(int argc, char** argv, std::string_view name)
    {
        try
        {
            const auto arguments = nom::jcfg::parse_config_arguments(argc, argv, NOM_CONFIG_KEY_VALUE);
            if (arguments.help)
            {
                std::cout << "Usage: " << name
                          << " [options]\nCapture public market data using an asynchronous MD logger.\n";
                nom::jcfg::print_config_help(std::cout);
                return 0;
            }
            if (!arguments.remaining_arguments.empty())
                throw std::invalid_argument("Unknown arguments; use --help");
            const auto config = nom::jcfg::load_config<Config>(arguments.options);
            if (arguments.options.check_config)
            {
                nom::jcfg::print_config_check(std::cout, config, arguments.options.check_mode);
                return 0;
            }
            nom::init_logger(nom::main_logger, *config.value.log);
            nom::relay<assembly<Config, Subscriber>> app(config.value);
            app.request(nom::event::app_start{});
            // Let transport callbacks and the writer drain before destroying the nodes.
            app.ctx().io.run();
            nom::flush_logger(nom::main_logger);
            return app.ctx().status() == nom::app_status::success ? 0 : 1;
        }
        catch (const std::exception& error)
        {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
} // namespace capture
