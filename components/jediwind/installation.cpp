#include "installation.hpp"

#include <components/debug/debuglog.hpp>
#include <components/files/conversion.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pk3archive.hpp>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace Jediwind
{
    namespace
    {
        bool hasPk3(const std::filesystem::path& dir)
        {
            std::error_code ec;
            if (!std::filesystem::is_directory(dir, ec))
                return false;
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
                if (entry.is_regular_file(ec) && Misc::StringUtils::lowerCase(entry.path().extension().string()) == ".pk3")
                    return true;
            return false;
        }

        /// Quoted tokens of a Valve KeyValues (.vdf/.acf) file, with "\\" escapes undone.
        std::vector<std::string> vdfTokens(const std::filesystem::path& file)
        {
            std::vector<std::string> tokens;
            std::ifstream stream(file, std::ios::binary);
            if (!stream)
                return tokens;
            std::stringstream buffer;
            buffer << stream.rdbuf();
            const std::string text = buffer.str();
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                if (text[i] != '"')
                    continue;
                std::string token;
                for (++i; i < text.size() && text[i] != '"'; ++i)
                {
                    if (text[i] == '\\' && i + 1 < text.size())
                        ++i;
                    token += text[i];
                }
                tokens.push_back(std::move(token));
            }
            return tokens;
        }

        std::optional<std::string> vdfValue(const std::vector<std::string>& tokens, std::string_view key)
        {
            for (std::size_t i = 0; i + 1 < tokens.size(); ++i)
                if (Misc::StringUtils::ciEqual(tokens[i], key))
                    return tokens[i + 1];
            return std::nullopt;
        }

        std::vector<std::filesystem::path> steamRoots()
        {
            std::vector<std::filesystem::path> roots;
#ifdef _WIN32
            wchar_t value[MAX_PATH * 2];
            DWORD size = sizeof(value);
            if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, value,
                    &size)
                == ERROR_SUCCESS)
                roots.emplace_back(value);
#else
            if (const char* home = std::getenv("HOME"))
            {
                roots.emplace_back(std::filesystem::path(home) / ".steam/steam");
                roots.emplace_back(std::filesystem::path(home) / ".local/share/Steam");
            }
#endif
            return roots;
        }
    }

    std::optional<std::filesystem::path> resolveBaseDirectory(const std::filesystem::path& configured)
    {
        if (configured.empty())
            return std::nullopt;
        for (const auto& candidate : { configured / "GameData" / "base", configured / "base", configured })
            if (hasPk3(candidate))
                return candidate;
        return std::nullopt;
    }

    std::optional<std::filesystem::path> detectSteamInstallation()
    {
        try
        {
            for (const auto& root : steamRoots())
            {
                std::vector<std::filesystem::path> libraries{ root };
                const auto tokens = vdfTokens(root / "steamapps" / "libraryfolders.vdf");
                for (std::size_t i = 0; i + 1 < tokens.size(); ++i)
                    if (Misc::StringUtils::ciEqual(tokens[i], "path"))
                        libraries.emplace_back(Files::pathFromUnicodeString(tokens[i + 1]));

                for (const auto& library : libraries)
                {
                    const auto steamapps = library / "steamapps";
                    const auto manifest = vdfTokens(steamapps / ("appmanifest_" + std::to_string(sJediAcademySteamAppId) + ".acf"));
                    const auto installDir = vdfValue(manifest, "installdir");
                    if (!installDir)
                        continue;
                    const auto path = steamapps / "common" / Files::pathFromUnicodeString(*installDir);
                    if (resolveBaseDirectory(path))
                        return path;
                }
            }
        }
        catch (const std::exception& e)
        {
            Log(Debug::Warning) << "Jedi Academy Steam detection failed: " << e.what();
        }
        return std::nullopt;
    }

    std::vector<std::filesystem::path> listPk3Archives(const std::filesystem::path& base)
    {
        std::vector<std::filesystem::path> result;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(base, ec))
            if (entry.is_regular_file(ec) && Misc::StringUtils::lowerCase(entry.path().extension().string()) == ".pk3")
                result.push_back(entry.path());
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
            return Misc::StringUtils::lowerCase(Files::pathToUnicodeString(a.filename()))
                < Misc::StringUtils::lowerCase(Files::pathToUnicodeString(b.filename()));
        });
        return result;
    }

    std::size_t registerJediAcademyArchives(VFS::Manager& vfs, const std::filesystem::path& base)
    {
        std::size_t mounted = 0;
        for (const auto& path : listPk3Archives(base))
        {
            try
            {
                vfs.addArchive(std::make_unique<VFS::Pk3Archive>(path));
                Log(Debug::Info) << "Mounted Jedi Academy archive " << path << " under '"
                                 << VFS::Pk3Archive::sDefaultMountPrefix << "'";
                ++mounted;
            }
            catch (const std::exception& e)
            {
                Log(Debug::Error) << "Skipping Jedi Academy archive " << path << ": " << e.what();
            }
        }
        return mounted;
    }

    std::size_t registerJediAcademyModArchives(VFS::Manager& vfs, const std::vector<std::filesystem::path>& archives)
    {
        std::size_t mounted = 0;
        for (const auto& path : archives)
        {
            try
            {
                vfs.addArchive(std::make_unique<VFS::Pk3Archive>(path));
                Log(Debug::Info) << "Mounted Jedi Academy mod archive " << path << " under '"
                                 << VFS::Pk3Archive::sDefaultMountPrefix << "'";
                ++mounted;
            }
            catch (const std::exception& e)
            {
                Log(Debug::Error) << "Skipping Jedi Academy mod archive " << path << ": " << e.what();
            }
        }
        return mounted;
    }
}
