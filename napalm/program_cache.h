#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <napalm/napalm_export.h>

namespace napalm
{
    /// The cache folder of the user on this system, empty when there is none.
    NAPALM_EXPORT std::filesystem::path userCacheFolder();

    /// Compiled programs on the disk. The cache only saves time, so a file that cannot be read or written is no error.
    class ProgramCache
    {
    public:
        /// An empty folder switches the cache off. The folder is created with the first program.
        NAPALM_EXPORT explicit ProgramCache(std::filesystem::path folder);
        /// The key holds everything the compiled program depends on.
        NAPALM_EXPORT std::optional<std::string> load(const std::string & name, std::string_view key) const;
        NAPALM_EXPORT void save(const std::string & name, std::string_view key, std::string_view binary) const;
    private:
        std::filesystem::path file(const std::string & name, std::string_view key) const;

        std::filesystem::path m_folder;
    };
}
