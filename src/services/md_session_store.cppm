// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/config.h>

export module nom.services:md_session_store;

import std;
import nom.core;

export namespace nom
{
    struct md_session_store_config
    {
        cfg_path folder_prefix;
        cfg_defaulted<cfg_string> datafile_prefix{};
        cfg_defaulted<cfg_bool> compression{true};

        std::expected<void, std::string> validate() const;
    };
    NOM_JCONFIG(md_session_store_config, folder_prefix, datafile_prefix, compression)

    class md_session_store
    {
    public:
        explicit md_session_store(const md_session_store_config& config, clock::time_point start = clock::now());
        ~md_session_store() noexcept;
        md_session_store(const md_session_store&) = delete;
        md_session_store& operator=(const md_session_store&) = delete;
        md_session_store(md_session_store&&) = delete;
        md_session_store& operator=(md_session_store&&) = delete;

        const std::filesystem::path& folder() const noexcept
        {
            return folder_;
        }
        std::filesystem::path meta_folder() const;
        void write(clock::time_point received_at, std::string_view bytes);
        void flush();

    private:
        void create_storage_folder(clock::time_point start);
        std::filesystem::path datafile_for_hour(clock::hour_point hour) const;
        void finalize_datafile();
        void publish_index() const;
        const md_session_store_config& config_;
        std::filesystem::path folder_;
        nlohmann::json file_index_;
        clock::hour_point latest_file_hour_{};
        clock::time_point last_record_at_{};
        std::uint64_t record_count_{};
        std::uint64_t size_bytes_{};
        std::optional<write_fstream> output_;
    };
} // namespace nom
