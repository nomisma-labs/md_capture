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
        cfg_path folder;
        cfg_defaulted<cfg_string> metafile{"manifest.json"};
        cfg_defaulted<cfg_string> datafile{};
        cfg_defaulted<cfg_bool> compression{true};

        std::expected<void, std::string> validate() const;
    };
    NOM_JCONFIG(md_session_store_config, folder, metafile, datafile, compression)

    class md_session_store
    {
    public:
        explicit md_session_store(md_session_store_config config, clock::time_point start = clock::now());
        ~md_session_store();
        md_session_store(const md_session_store&) = delete;
        md_session_store& operator=(const md_session_store&) = delete;
        md_session_store(md_session_store&&) = delete;
        md_session_store& operator=(md_session_store&&) = delete;

        const std::filesystem::path& folder() const noexcept
        {
            return folder_;
        }
        std::filesystem::path metafile() const;
        std::filesystem::path datafile(clock::time_point received_at) const;
        // Append an encoded record using its original receive timestamp.
        void write(clock::time_point received_at, std::string_view bytes);
        // Finalize the current file and report any buffered write or close errors.
        void close();

    private:
        std::filesystem::path datafile_for_hour(clock::hour_point hour) const;
        md_session_store_config config_;
        std::filesystem::path folder_;
        struct hourly_output;
        std::unique_ptr<hourly_output> output_;
    };
} // namespace nom
