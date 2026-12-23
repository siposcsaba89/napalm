#include "program_cache.h"

#include <cstdint>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <random>
#include <utility>

namespace napalm
{
    namespace
    {
        std::string hash(std::string_view data)
        {
            uint64_t value = 0xcbf29ce484222325u;
            for (const char c : data)
                value = (value ^ static_cast<unsigned char>(c)) * 0x100000001b3u;
            return std::format("{:016x}", value);
        }

#ifndef _WIN32
        std::filesystem::path environmentPath(const char * name)
        {
            const char * value = std::getenv(name);
            return value ? value : "";
        }
#endif
    }

    std::filesystem::path userCacheFolder()
    {
#ifdef _WIN32
        wchar_t * value = nullptr;
        size_t size = 0;
        if (_wdupenv_s(&value, &size, L"LOCALAPPDATA") != 0 || !value)
            return {};
        std::filesystem::path folder = value;
        std::free(value);
        return folder;
#else
        const std::filesystem::path home = environmentPath("HOME");
#ifdef __APPLE__
        return home.empty() ? home : home / "Library" / "Caches";
#else
        const std::filesystem::path cache = environmentPath("XDG_CACHE_HOME");
        return cache.is_absolute() ? cache : home.empty() ? home : home / ".cache";
#endif
#endif
    }

    ProgramCache::ProgramCache(std::filesystem::path folder) : m_folder(std::move(folder))
    {
    }

    std::optional<std::string> ProgramCache::load(const std::string & name, std::string_view key) const
    {
        if (m_folder.empty())
            return std::nullopt;
        std::ifstream in(file(name, key), std::ios::binary);
        std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const size_t hash_size = hash({}).size();
        if (content.size() <= hash_size || hash(std::string_view(content).substr(hash_size)) != content.substr(0, hash_size))
            return std::nullopt;
        return content.substr(hash_size);
    }

    void ProgramCache::save(const std::string & name, std::string_view key, std::string_view binary) const
    {
        if (m_folder.empty() || binary.empty())
            return;
        std::error_code error;
        std::filesystem::create_directories(m_folder, error);
        const std::filesystem::path target = file(name, key);
        // other processes may read or write the same file
        std::filesystem::path temporary = target;
        temporary += std::format(".{:08x}.tmp", std::random_device()());
        std::ofstream out(temporary, std::ios::binary);
        out << hash(binary) << binary;
        out.close();
        if (out)
            std::filesystem::rename(temporary, target, error);
        if (!out || error)
            std::filesystem::remove(temporary, error);
    }

    std::filesystem::path ProgramCache::file(const std::string & name, std::string_view key) const
    {
        return m_folder / (name + "-" + hash(key) + ".bin");
    }
}
