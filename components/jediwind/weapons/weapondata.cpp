#include "weapondata.hpp"

#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>

namespace Jediwind::Weapons
{
    namespace
    {
        std::string_view trim(std::string_view text)
        {
            const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
            while (!text.empty() && space(text.front()))
                text.remove_prefix(1);
            while (!text.empty() && space(text.back()))
                text.remove_suffix(1);
            return text;
        }

        std::string withoutExtension(std::string_view path)
        {
            const std::size_t slash = path.find_last_of("/\\");
            const std::size_t dot = path.rfind('.');
            if (dot != std::string_view::npos && (slash == std::string_view::npos || dot > slash))
                path = path.substr(0, dot);
            std::string result(path);
            std::replace(result.begin(), result.end(), '\\', '/');
            return result;
        }
    }

    std::string_view WeaponBlock::get(std::string_view key) const
    {
        const auto found = mValues.find(key);
        return found == mValues.end() ? std::string_view() : std::string_view(found->second);
    }

    std::optional<float> WeaponBlock::getFloat(std::string_view key) const
    {
        const std::string_view text = get(key);
        if (text.empty())
            return std::nullopt;
        float value = 0.f;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc() || !std::isfinite(value))
            return std::nullopt;
        return value;
    }

    int WeaponBlock::barrelCount() const
    {
        const std::optional<float> count = getFloat("barrelcount");
        return count ? std::clamp(static_cast<int>(*count), 0, 4) : 0;
    }

    std::optional<float> WeaponBlock::fireTime(bool alt) const
    {
        const std::optional<float> milliseconds = getFloat(alt ? "altfiretime" : "firetime");
        if (!milliseconds || *milliseconds <= 0.f)
            return std::nullopt;
        return *milliseconds / 1000.f;
    }

    std::string WeaponBlock::muzzleEffect(bool alt) const
    {
        const std::string_view name = get(alt ? "altmuzzleeffect" : "muzzleeffect");
        if (name.empty())
            return {};
        return "effects/" + withoutExtension(name) + ".efx";
    }

    std::string WeaponBlock::selectSound() const
    {
        return withoutExtension(get("selectsound"));
    }

    std::vector<WeaponBlock> parseWeaponData(std::string_view text, std::vector<WeaponDataIssue>* issues)
    {
        std::vector<WeaponBlock> blocks;
        const auto report = [&](int line, std::string message) {
            if (issues)
                issues->push_back({ line, std::move(message) });
        };

        bool inBlock = false;
        bool ammunition = false;
        int blockLine = 0;
        WeaponBlock block;
        int lineNumber = 0;
        std::size_t position = 0;
        while (position <= text.size())
        {
            const std::size_t end = std::min(text.find('\n', position), text.size());
            std::string_view line = text.substr(position, end - position);
            position = end + 1;
            ++lineNumber;
            if (const std::size_t comment = line.find("//"); comment != std::string_view::npos)
                line = line.substr(0, comment);
            line = trim(line);
            if (line.empty())
                continue;

            if (line.front() == '{')
            {
                if (inBlock)
                    report(blockLine, "block is not closed before the next one opens");
                inBlock = true;
                ammunition = false;
                blockLine = lineNumber;
                block = WeaponBlock();
                line = trim(line.substr(1));
                if (line.empty())
                    continue;
            }
            bool closes = false;
            if (line.back() == '}')
            {
                closes = true;
                line = trim(line.substr(0, line.size() - 1));
            }
            if (!line.empty())
            {
                if (!inBlock)
                    report(lineNumber, "text outside a block");
                else
                {
                    const std::size_t split = line.find_first_of(" \t");
                    const std::string key = Misc::StringUtils::lowerCase(line.substr(0, split));
                    std::string_view value = split == std::string_view::npos ? std::string_view() : trim(line.substr(split));
                    if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                        value = value.substr(1, value.size() - 2);
                    if (key == "weapontype")
                        {
                        block.mType = std::string(value);
                        for (char& c : block.mType)
                            if (c >= 'a' && c <= 'z')
                                c = static_cast<char>(c - 'a' + 'A');
                    }
                    else if (key == "ammo")
                        ammunition = true;
                    else
                        block.mValues[key] = std::string(value);
                }
            }
            if (closes)
            {
                if (!inBlock)
                    report(lineNumber, "'}' without a block");
                else if (!ammunition)
                {
                    if (block.mType.empty())
                        report(blockLine, "block has no weapontype");
                    else
                        blocks.push_back(std::move(block));
                }
                inBlock = false;
            }
        }
        if (inBlock)
            report(blockLine, "block is not closed");
        return blocks;
    }

    const WeaponBlock* findWeaponBlock(const std::vector<WeaponBlock>& blocks, std::string_view type)
    {
        for (const WeaponBlock& block : blocks)
            if (Misc::StringUtils::ciEqual(block.mType, type))
                return &block;
        return nullptr;
    }

    GunData applyWeaponData(const GunSpec& spec, const WeaponBlock* block)
    {
        GunData data;
        data.mSpec = spec;
        data.mViewModel = std::string(spec.mViewModel);
        data.mPrimaryMuzzleEffect = std::string(spec.mPrimary.mMuzzleEffect);
        data.mAltMuzzleEffect = std::string(spec.mAlt.mMuzzleEffect);
        data.mSelectSound = std::string(spec.mSelectSound);
        if (!block)
            return data;
        if (!block->viewModel().empty())
        {
            data.mViewModel = std::string(block->viewModel());
            std::replace(data.mViewModel.begin(), data.mViewModel.end(), '\\', '/');
        }
        data.mBarrels = block->barrelCount();
        if (const std::optional<float> time = block->fireTime(false))
            data.mSpec.mPrimary.mFireTime = *time;
        if (const std::optional<float> time = block->fireTime(true))
            data.mSpec.mAlt.mFireTime = *time;
        if (std::string effect = block->muzzleEffect(false); !effect.empty())
            data.mPrimaryMuzzleEffect = std::move(effect);
        if (std::string effect = block->muzzleEffect(true); !effect.empty())
            data.mAltMuzzleEffect = std::move(effect);
        if (std::string sound = block->selectSound(); !sound.empty())
            data.mSelectSound = std::move(sound);
        return data;
    }
}
