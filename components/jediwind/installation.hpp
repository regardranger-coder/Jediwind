#ifndef OPENMW_COMPONENTS_JEDIWIND_INSTALLATION_H
#define OPENMW_COMPONENTS_JEDIWIND_INSTALLATION_H

#include <filesystem>
#include <optional>
#include <vector>

namespace VFS
{
    class Manager;
}

namespace Jediwind
{
    /// Steam application id of Star Wars Jedi Knight: Jedi Academy.
    inline constexpr unsigned sJediAcademySteamAppId = 6020;

    /// Accepts the installation root, its "GameData" directory or "GameData/base"
    /// and returns the directory that actually holds the retail PK3 archives.
    std::optional<std::filesystem::path> resolveBaseDirectory(const std::filesystem::path& configured);

    /// Looks for a Steam installation of app 6020 in every Steam library.
    /// Returns the installation root, or nothing. Never throws.
    std::optional<std::filesystem::path> detectSteamInstallation();

    /// *.pk3 files directly inside `base`, ordered so that later entries have
    /// higher priority (case-insensitive ascending, as id Tech 3 does).
    std::vector<std::filesystem::path> listPk3Archives(const std::filesystem::path& base);

    /// Adds the PK3 archives of `base` to `vfs` under the "jediacademy/" prefix.
    /// Must be called before the Morrowind archives are registered so that
    /// Morrowind content always wins. Unreadable archives are logged and
    /// skipped: Morrowind must stay playable. Returns the number mounted.
    std::size_t registerJediAcademyArchives(VFS::Manager& vfs, const std::filesystem::path& base);

    /// Adds extra PK3 archives (Jedi Academy mods) under "jediacademy/", in the
    /// given order, after registerJediAcademyArchives: their files win over
    /// the installation's. Missing or unreadable archives are logged and skipped.
    std::size_t registerJediAcademyModArchives(VFS::Manager& vfs, const std::vector<std::filesystem::path>& archives);
}

#endif
