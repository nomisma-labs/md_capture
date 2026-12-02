// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/iostreams/filter/gzip.hpp>
#include <boost/iostreams/filtering_stream.hpp>

module nom.services;

import std;
import nom.core;

namespace nom
{
    namespace
    {
        bool is_filename(std::string_view name)
        {
            return !name.empty() && name != "." && name != ".." && !name.contains('\0') &&
                   name.find_first_of("/\\") == std::string_view::npos && !std::filesystem::path(name).has_root_name();
        }
    } // namespace

    struct md_session_store::hourly_output
    {
        clock::hour_point hour;
        std::ofstream file;
        boost::iostreams::filtering_ostream output;

        hourly_output(clock::hour_point file_hour, const std::filesystem::path& path, bool gzip) : hour(file_hour)
        {
            file.exceptions(std::ios::failbit | std::ios::badbit);
            file.open(path, std::ios::binary | std::ios::app);
            if (gzip)
                output.push(boost::iostreams::gzip_compressor{});
            output.push(file);
            output.exceptions(std::ios::failbit | std::ios::badbit);
        }

        void close()
        {
            output.flush();
            output.reset();
            file.close();
        }
    };

    std::expected<void, std::string> md_session_store_config::validate() const
    {
        const auto prefix = std::filesystem::path(folder.path).filename();
        if (folder.path.contains('\0') || prefix.empty() || prefix == "." || prefix == "..")
            return std::unexpected("/folder must end in a session folder prefix");
        if (!is_filename(*metafile))
            return std::unexpected("/metafile must be a filename");
        if (!datafile->empty() && !is_filename(*datafile))
            return std::unexpected("/datafile must be empty or a filename prefix");
        return {};
    }

    md_session_store::md_session_store(md_session_store_config config, clock::time_point start)
        : config_(std::move(config))
    {
        using namespace std::chrono;
        if (const auto valid = config_.validate(); !valid)
            throw std::invalid_argument(valid.error());
        const auto prefix = std::filesystem::absolute(config_.folder.path);
        std::filesystem::create_directories(prefix.parent_path());
        for (auto stamp = floor<milliseconds>(start);; stamp += milliseconds{1})
        {
            const auto whole_seconds = floor<seconds>(stamp);
            folder_ = prefix;
            folder_ += std::format("-{:%Y%m%d-%H%M%S}-{:03}", whole_seconds, (stamp - whole_seconds).count());
            std::error_code ec;
            if (std::filesystem::create_directory(folder_, ec))
                break;
            if (ec && ec != std::errc::file_exists)
                throw std::filesystem::filesystem_error("create MD session folder", folder_, ec);
        }
    }

    std::filesystem::path md_session_store::metafile() const
    {
        return folder_ / *config_.metafile;
    }

    std::filesystem::path md_session_store::datafile(clock::time_point received_at) const
    {
        return datafile_for_hour(clock::hour_start(received_at));
    }

    std::filesystem::path md_session_store::datafile_for_hour(clock::hour_point hour) const
    {
        const std::string prefix = config_.datafile->empty() ? "" : *config_.datafile + '-';
        return folder_ / std::format("{}{:%Y%m%d-%H}.dat{}", prefix, hour, *config_.compression ? ".gz" : "");
    }

    md_session_store::~md_session_store() = default;

    void md_session_store::write(clock::time_point received_at, std::string_view bytes)
    {
        if (bytes.empty())
            return;
        const auto hour = clock::hour_start(received_at);
        if (!output_ || output_->hour != hour)
        {
            const auto path = datafile_for_hour(hour);
            if (path == metafile())
                throw std::invalid_argument("MD data filename conflicts with metafile: " + path.string());
            close();
            output_ = std::make_unique<hourly_output>(hour, path, *config_.compression);
        }
        output_->output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }

    void md_session_store::close()
    {
        if (auto current = std::move(output_))
            current->close();
    }
} // namespace nom
