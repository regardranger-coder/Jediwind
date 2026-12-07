#include "animationconfig.hpp"

#include <components/misc/strings/lower.hpp>

#include <charconv>

namespace Jediwind::Ghoul2
{
    float AnimationSequence::durationSeconds() const
    {
        const float fps = framesPerSecond();
        return fps > 0.f ? static_cast<float>(mFrameCount) / fps : 0.f;
    }

    namespace
    {
        bool isSpace(char c)
        {
            return c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f';
        }

        std::vector<std::string_view> split(std::string_view line)
        {
            std::vector<std::string_view> fields;
            std::size_t i = 0;
            while (i < line.size())
            {
                while (i < line.size() && isSpace(line[i]))
                    ++i;
                const std::size_t start = i;
                while (i < line.size() && !isSpace(line[i]))
                    ++i;
                if (i > start)
                    fields.push_back(line.substr(start, i - start));
            }
            return fields;
        }

        std::optional<int> toInt(std::string_view s)
        {
            int value = 0;
            const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
            if (ec != std::errc() || ptr != s.data() + s.size())
                return std::nullopt;
            return value;
        }
    }

    AnimationConfig AnimationConfig::parse(std::string_view text)
    {
        AnimationConfig config;
        int lineNumber = 0;
        std::size_t pos = 0;
        while (pos <= text.size())
        {
            std::size_t end = text.find('\n', pos);
            if (end == std::string_view::npos)
                end = text.size();
            std::string_view line = text.substr(pos, end - pos);
            pos = end + 1;
            ++lineNumber;

            if (const auto comment = line.find("//"); comment != std::string_view::npos)
                line = line.substr(0, comment);
            const auto fields = split(line);
            if (fields.empty())
                continue;
            if (fields.size() < 5)
            {
                config.mIssues.push_back({ lineNumber, "expected 5 fields, found " + std::to_string(fields.size()) });
                continue;
            }

            AnimationSequence sequence;
            sequence.mName = std::string(fields[0]);
            const auto first = toInt(fields[1]);
            const auto count = toInt(fields[2]);
            const auto loop = toInt(fields[3]);
            const auto speed = toInt(fields[4]);
            if (!first || !count || !loop || !speed)
            {
                config.mIssues.push_back({ lineNumber, "non-numeric field in sequence " + sequence.mName });
                continue;
            }
            sequence.mFirstFrame = *first;
            sequence.mFrameCount = *count;
            sequence.mLoopFrame = *loop;
            sequence.mFrameSpeed = *speed;
            if (sequence.mFirstFrame < 0 || sequence.mFrameCount <= 0)
            {
                config.mIssues.push_back({ lineNumber, "invalid frame range in sequence " + sequence.mName });
                continue;
            }
            if (sequence.mLoopFrame >= sequence.mFrameCount)
            {
                config.mIssues.push_back({ lineNumber, "loop frame outside sequence " + sequence.mName });
                sequence.mLoopFrame = -1;
            }

            const std::string key = Misc::StringUtils::lowerCase(sequence.mName);
            if (const auto it = config.mByName.find(key); it != config.mByName.end())
            {
                config.mIssues.push_back({ lineNumber, "duplicate sequence " + sequence.mName + " (later wins)" });
                config.mSequences[it->second] = std::move(sequence);
                continue;
            }
            config.mByName.emplace(key, config.mSequences.size());
            config.mSequences.push_back(std::move(sequence));
        }
        return config;
    }

    const AnimationSequence* AnimationConfig::find(std::string_view name) const
    {
        const auto it = mByName.find(Misc::StringUtils::lowerCase(name));
        return it == mByName.end() ? nullptr : &mSequences[it->second];
    }

    std::vector<std::string> AnimationConfig::validateAgainst(std::size_t frameCount) const
    {
        std::vector<std::string> problems;
        for (const auto& s : mSequences)
            if (static_cast<std::size_t>(s.mFirstFrame) + static_cast<std::size_t>(s.mFrameCount) > frameCount)
                problems.push_back(s.mName + " ends at frame " + std::to_string(s.mFirstFrame + s.mFrameCount)
                    + " but the library has " + std::to_string(frameCount));
        return problems;
    }
}
