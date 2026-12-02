// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

// Keep the fortified snprintf declaration visible to GCC 16 when formatting UTC filenames.
#include <cstdio>

module nom.services;

import std;
import nom.core;

namespace nom
{
    bool is_filename(std::string_view name)
    {
        return !name.empty() && name != "." && name != ".." && !name.contains('\0') &&
               name.find_first_of("/\\") == std::string_view::npos && !std::filesystem::path(name).has_root_name();
    }

    std::expected<void, std::string> md_session_store_config::validate() const
    {
        const auto prefix = std::filesystem::path(folder_prefix.path).filename();
        if (folder_prefix.path.contains('\0') || prefix.empty() || prefix == "." || prefix == "..")
            return std::unexpected("/folder_prefix must end in a session folder prefix");
        if (!is_filename(*metafile))
            return std::unexpected("/metafile must be a filename");
        if (!datafile_prefix->empty() && !is_filename(*datafile_prefix))
            return std::unexpected("/datafile_prefix must be empty or a filename prefix");
        return {};
    }

    const md_session_store_config& checked(const md_session_store_config& config)
    {
        if (const auto valid = config.validate(); !valid)
            throw std::invalid_argument(valid.error());
        return config;
    }

    md_session_store::md_session_store(const md_session_store_config& config, clock::time_point start)
        : config_(checked(config))
    {
        create_storage_folder(start);
    }

    void md_session_store::create_storage_folder(clock::time_point start)
    {
        using namespace std::chrono;
        const auto prefix = std::filesystem::absolute(config_.folder_prefix.path);
        std::filesystem::create_directories(prefix.parent_path());
        constexpr int max_attempts = 100;
        const auto first_stamp = floor<milliseconds>(start);
        for (int attempt = 0; attempt < max_attempts; ++attempt)
        {
            const auto stamp = first_stamp + milliseconds{attempt};
            const auto whole_seconds = floor<seconds>(stamp);
            folder_ = prefix;
            folder_ += std::format("-{:%Y%m%d-%H%M%S}-{:03}", whole_seconds, (stamp - whole_seconds).count());
            std::error_code ec;
            if (std::filesystem::create_directory(folder_, ec))
                return;
            if (ec && ec != std::errc::file_exists)
                throw std::filesystem::filesystem_error("create MD session folder", folder_, ec);
        }
        throw std::filesystem::filesystem_error(
            std::format("create MD session folder: all {} names are occupied", max_attempts),
            folder_,
            std::make_error_code(std::errc::file_exists));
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
        std::string filename = *config_.datafile_prefix;
        if (!filename.empty())
            filename += '-';
        filename += std::format("{:%Y%m%d-%H}", hour);
        if (*config_.compression)
            filename += ".dat.gz";
        else
            filename += ".dat";
        return folder_ / filename;
    }

    void md_session_store::write(clock::time_point received_at, std::string_view bytes)
    {
        if (bytes.empty())
            return;
        const auto hour = clock::hour_start(received_at);
        if (!output_ || hour > latest_file_hour_)
        {
            const auto path = datafile_for_hour(hour);
            if (path == metafile())
                throw std::invalid_argument("MD data filename conflicts with metafile: " + path.string());
            if (std::filesystem::exists(std::filesystem::symlink_status(path)))
                throw std::filesystem::filesystem_error(
                    "MD data file already exists", path, std::make_error_code(std::errc::file_exists));
            flush();
            write_fstream next(path);
            next.stream().exceptions(std::ios::failbit | std::ios::badbit);
            output_ = std::move(next);
            latest_file_hour_ = hour;
        }
        output_->stream().write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }

    void md_session_store::flush()
    {
        if (output_)
            output_->stream().flush();
    }
} // namespace nom
