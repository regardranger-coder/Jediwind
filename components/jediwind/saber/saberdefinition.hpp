#ifndef OPENMW_COMPONENTS_JEDIWIND_SABER_SABERDEFINITION_H
#define OPENMW_COMPONENTS_JEDIWIND_SABER_SABERDEFINITION_H

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Saber
{
    /// One entry of a Jedi Academy saber definition file (ext_data/sabers/*.sab):
    ///
    ///     single_1
    ///     {
    ///         saberModel  "models/weapons2/saber_1/saber_1.glm"
    ///         soundLoop   "sound/weapons/saber/saberhum4.wav"
    ///         saberLength 40
    ///     }
    ///
    /// Values are kept as text under lower-case keys; the accessors below read
    /// the fields Jediwind uses. Layout in docs/jediwind/formats.md.
    struct SaberDefinition
    {
        std::string mName; ///< lower case
        std::map<std::string, std::string, std::less<>> mValues; ///< lower-case key -> value

        std::string_view get(std::string_view key) const;
        std::optional<float> getFloat(std::string_view key) const;

        std::string_view model() const { return get("sabermodel"); }
        std::string_view type() const { return get("sabertype"); } ///< e.g. SABER_SINGLE, SABER_STAFF
        std::string_view soundOn() const { return get("soundon"); }
        std::string_view soundLoop() const { return get("soundloop"); }
        std::string_view soundOff() const { return get("soundoff"); }
        /// Blades the hilt draws (numBlades, default 1, clamped to 1..8).
        int bladeCount() const;
        /// Length of blade `index` (0-based) in Jedi Academy units: saberLength<n>
        /// for blades after the first, else saberLength, else 40.
        float bladeLength(int index) const;
        /// Colour name of blade `index` (saberColor<n> or saberColor), lower case.
        std::string bladeColor(int index) const;
    };

    struct SaberParseIssue
    {
        int mLine = 0;
        std::string mMessage;
    };

    /// Parses every definition in a .sab file. `//` and `/* */` comments are
    /// skipped; a value is the rest of the key's line (quotes removed). A
    /// malformed block is reported and skipped, never fatal.
    std::vector<SaberDefinition> parseSaberDefinitions(std::string_view text, std::vector<SaberParseIssue>* issues = nullptr);
}

#endif
