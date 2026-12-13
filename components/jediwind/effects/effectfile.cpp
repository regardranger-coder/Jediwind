#include "effectfile.hpp"

#include <components/misc/strings/algorithm.hpp>

#include <algorithm>
#include <osg/Math>
#include <cmath>
#include <charconv>
#include <optional>

namespace Jediwind::Effects
{
    namespace
    {
        struct Line
        {
            std::size_t mNumber = 0;
            std::vector<std::string> mTokens;
            std::string mRest; ///< everything after the first token, trimmed
        };

        bool isSpace(char c)
        {
            return c == ' ' || c == '\t' || c == '\r' || c == '\n';
        }

        std::string_view trim(std::string_view text)
        {
            while (!text.empty() && isSpace(text.front()))
                text.remove_prefix(1);
            while (!text.empty() && isSpace(text.back()))
                text.remove_suffix(1);
            return text;
        }

        /// Non-empty lines without comments; a brace or bracket glued to a
        /// word ("Tail {") becomes a line of its own.
        std::vector<Line> splitLines(std::string_view text)
        {
            std::vector<Line> lines;
            std::size_t number = 0;
            while (!text.empty())
            {
                const std::size_t end = text.find('\n');
                std::string_view raw = text.substr(0, end);
                text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
                ++number;
                if (const std::size_t comment = raw.find("//"); comment != std::string_view::npos)
                    raw = raw.substr(0, comment);
                raw = trim(raw);

                std::string_view trailing;
                if (raw.size() > 1 && (raw.back() == '{' || raw.back() == '['))
                {
                    trailing = raw.substr(raw.size() - 1);
                    raw = trim(raw.substr(0, raw.size() - 1));
                }

                if (!raw.empty())
                {
                    Line line;
                    line.mNumber = number;
                    std::string_view rest = raw;
                    while (!rest.empty())
                    {
                        std::size_t length = 0;
                        while (length < rest.size() && !isSpace(rest[length]))
                            ++length;
                        line.mTokens.emplace_back(rest.substr(0, length));
                        rest = trim(rest.substr(length));
                        if (line.mTokens.size() == 1)
                            line.mRest = std::string(rest);
                    }
                    lines.push_back(std::move(line));
                }
                if (!trailing.empty())
                    lines.push_back(Line{ number, { std::string(trailing) }, {} });
            }
            return lines;
        }

        class Parser
        {
        public:
            Parser(std::vector<Line> lines, std::vector<EffectParseIssue>* issues)
                : mLines(std::move(lines))
                , mIssues(issues)
            {
            }

            EffectFile parse()
            {
                EffectFile file;
                while (mPos < mLines.size())
                {
                    const Line& line = mLines[mPos];
                    const std::string& key = line.mTokens.front();
                    if (Misc::StringUtils::ciEqual(key, "repeatDelay"))
                    {
                        file.mRepeatDelay = range(line).mMax;
                        ++mPos;
                    }
                    else if (opensBlock("{"))
                    {
                        mPos += 2;
                        file.mPrimitives.push_back(primitive(key));
                    }
                    else
                    {
                        issue(line, "unexpected '" + key + "' outside a block");
                        ++mPos;
                    }
                }
                return file;
            }

        private:
            /// The current line is a single word and the next line is `brace`.
            bool opensBlock(std::string_view brace) const
            {
                return mLines[mPos].mTokens.size() == 1 && mPos + 1 < mLines.size()
                    && mLines[mPos + 1].mTokens.size() == 1 && mLines[mPos + 1].mTokens.front() == brace;
            }

            bool closes(std::string_view brace) const
            {
                return mLines[mPos].mTokens.size() == 1 && mLines[mPos].mTokens.front() == brace;
            }

            void issue(const Line& line, std::string message)
            {
                if (mIssues != nullptr)
                    mIssues->push_back(EffectParseIssue{ line.mNumber, std::move(message) });
            }

            std::vector<float> numbers(const Line& line)
            {
                std::vector<float> values;
                for (std::size_t i = 1; i < line.mTokens.size(); ++i)
                {
                    const std::string& token = line.mTokens[i];
                    float value = 0.f;
                    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
                    if (error != std::errc() || end != token.data() + token.size())
                    {
                        issue(line, "'" + token + "' is not a number");
                        continue;
                    }
                    values.push_back(value);
                }
                return values;
            }

            Range range(const Line& line)
            {
                const std::vector<float> values = numbers(line);
                if (values.size() == 1)
                    return Range{ values[0], values[0] };
                if (values.size() == 2)
                    return Range{ values[0], values[1] };
                issue(line, "'" + line.mTokens.front() + "' needs one or two numbers");
                return values.empty() ? Range{} : Range{ values[0], values[0] };
            }

            VecRange vecRange(const Line& line)
            {
                const std::vector<float> values = numbers(line);
                if (values.size() == 3)
                {
                    const osg::Vec3f value(values[0], values[1], values[2]);
                    return VecRange{ value, value };
                }
                if (values.size() == 6)
                    return VecRange{ osg::Vec3f(values[0], values[1], values[2]),
                        osg::Vec3f(values[3], values[4], values[5]) };
                issue(line, "'" + line.mTokens.front() + "' needs three or six numbers");
                return VecRange{};
            }

            /// Skips a block whose opening line is at mPos.
            void skipBlock()
            {
                int depth = 0;
                for (; mPos < mLines.size(); ++mPos)
                {
                    const std::string& token = mLines[mPos].mTokens.front();
                    if (token == "{" || token == "[")
                        ++depth;
                    else if ((token == "}" || token == "]") && --depth == 0)
                    {
                        ++mPos;
                        return;
                    }
                }
            }

            std::vector<std::string> list()
            {
                std::vector<std::string> entries;
                for (; mPos < mLines.size() && !closes("]"); ++mPos)
                    entries.push_back(mLines[mPos].mTokens.front());
                ++mPos;
                return entries;
            }

            template <class T, class Read>
            Curve<T> curve(Curve<T> result, Read read)
            {
                bool hasEnd = false;
                std::optional<Interpolation> flags;
                for (; mPos < mLines.size() && !closes("}"); ++mPos)
                {
                    const Line& line = mLines[mPos];
                    const std::string& key = line.mTokens.front();
                    if (Misc::StringUtils::ciEqual(key, "start"))
                    {
                        result.mStart = read(line);
                        if (!hasEnd)
                            result.mEnd = result.mStart;
                    }
                    else if (Misc::StringUtils::ciEqual(key, "end"))
                    {
                        result.mEnd = read(line);
                        hasEnd = true;
                    }
                    else if (Misc::StringUtils::ciEqual(key, "parm"))
                        result.mParm = range(line).mMin;
                    else if (Misc::StringUtils::ciEqual(key, "flags"))
                    {
                        for (std::size_t i = 1; i < line.mTokens.size(); ++i)
                        {
                            if (Misc::StringUtils::ciEqual(line.mTokens[i], "nonlinear"))
                                flags = Interpolation::NonLinear;
                            else if (Misc::StringUtils::ciEqual(line.mTokens[i], "linear"))
                                flags = Interpolation::Linear;
                            else if (Misc::StringUtils::ciEqual(line.mTokens[i], "clamp"))
                                flags = Interpolation::Clamp;
                            else if (Misc::StringUtils::ciEqual(line.mTokens[i], "wave"))
                            {
                                flags = Interpolation::Linear;
                                result.mWave = true;
                            }
                            else
                            {
                                issue(line, "curve flag '" + line.mTokens[i] + "' is drawn as linear");
                                flags = Interpolation::Linear;
                            }
                        }
                    }
                    else
                        issue(line, "unknown curve key '" + key + "'");
                }
                ++mPos;
                // An end value without flags runs linearly.
                result.mInterpolation = hasEnd ? flags.value_or(Interpolation::Linear) : Interpolation::Constant;
                return result;
            }

            Primitive primitive(const std::string& typeName)
            {
                Primitive result;
                result.mTypeName = typeName;
                if (Misc::StringUtils::ciEqual(typeName, "Particle"))
                    result.mType = PrimitiveType::Particle;
                else if (Misc::StringUtils::ciEqual(typeName, "Tail"))
                    result.mType = PrimitiveType::Tail;
                else if (Misc::StringUtils::ciEqual(typeName, "Sound"))
                    result.mType = PrimitiveType::Sound;
                else if (Misc::StringUtils::ciEqual(typeName, "OrientedParticle"))
                    result.mType = PrimitiveType::OrientedParticle;
                else if (Misc::StringUtils::ciEqual(typeName, "Line"))
                    result.mType = PrimitiveType::Line;
                else if (Misc::StringUtils::ciEqual(typeName, "Electricity"))
                    result.mType = PrimitiveType::Electricity;
                else if (Misc::StringUtils::ciEqual(typeName, "Cylinder"))
                    result.mType = PrimitiveType::Cylinder;
                else if (Misc::StringUtils::ciEqual(typeName, "Decal"))
                    result.mType = PrimitiveType::Decal;
                else if (Misc::StringUtils::ciEqual(typeName, "FxRunner"))
                    result.mType = PrimitiveType::FxRunner;
                else
                    issue(mLines[mPos - 2], "primitive '" + typeName + "' is not drawn");

                const auto readRange = [this](const Line& line) { return range(line); };
                const auto readVec = [this](const Line& line) { return vecRange(line); };

                while (mPos < mLines.size() && !closes("}"))
                {
                    const Line& line = mLines[mPos];
                    const std::string& key = line.mTokens.front();
                    const auto is = [&key](std::string_view name) { return Misc::StringUtils::ciEqual(key, name); };

                    if (opensBlock("{"))
                    {
                        mPos += 2;
                        if (is("alpha"))
                            result.mAlpha = curve(result.mAlpha, readRange);
                        else if (is("size2"))
                            result.mSize2 = curve(result.mSize2, readRange);
                        else if (is("size") || is("width"))
                            result.mSize = curve(result.mSize, readRange);
                        else if (is("length"))
                            result.mLength = curve(result.mLength, readRange);
                        else if (is("rgb"))
                            result.mRgb = curve(result.mRgb, readVec);
                        else
                        {
                            issue(line, "block '" + key + "' is ignored");
                            mPos -= 1;
                            skipBlock();
                        }
                        continue;
                    }
                    if (opensBlock("["))
                    {
                        mPos += 2;
                        if (is("shaders") || is("shader"))
                            result.mShaders = list();
                        else if (is("sounds"))
                            result.mSounds = list();
                        else if (is("playfx"))
                            result.mPlayFx = list();
                        else
                        {
                            issue(line, "list '" + key + "' is ignored");
                            list();
                        }
                        continue;
                    }

                    if (is("spawnFlags"))
                    {
                        for (std::size_t i = 1; i < line.mTokens.size(); ++i)
                        {
                            const std::string& flag = line.mTokens[i];
                            if (Misc::StringUtils::ciEqual(flag, "orgOnSphere"))
                                result.mOrgOnSphere = true;
                            else if (Misc::StringUtils::ciEqual(flag, "axisFromSphere"))
                                result.mAxisFromSphere = true;
                            else if (Misc::StringUtils::ciEqual(flag, "rgbComponentInterpolation"))
                                result.mRgbComponentInterpolation = true;
                            else if (Misc::StringUtils::ciEqual(flag, "evenDistribution"))
                                result.mEvenDistribution = true;
                            else
                                issue(line, "spawn flag '" + flag + "' is ignored");
                        }
                    }
                    else if (is("name"))
                        result.mName = line.mRest;
                    else if (is("count"))
                        result.mCount = range(line);
                    else if (is("life"))
                        result.mLife = range(line);
                    else if (is("delay"))
                        result.mDelay = range(line);
                    else if (is("radius"))
                        result.mRadius = range(line);
                    else if (is("intensity"))
                        result.mIntensity = range(line);
                    else if (is("gravity"))
                        result.mGravity = range(line);
                    else if (is("origin"))
                        result.mOrigin = vecRange(line);
                    else if (is("origin2"))
                        result.mOrigin2 = vecRange(line);
                    else if (is("bounce"))
                        result.mBounce = range(line);
                    else if (is("velocity") || is("vel"))
                        result.mVelocity = vecRange(line);
                    else if (is("acceleration") || is("accel"))
                        result.mAcceleration = vecRange(line);
                    else if (is("rotation"))
                        result.mRotation = range(line);
                    else if (is("rotationDelta"))
                        result.mRotationDelta = range(line);
                    else if (is("flags"))
                    {
                        for (std::size_t i = 1; i < line.mTokens.size(); ++i)
                        {
                            if (Misc::StringUtils::ciEqual(line.mTokens[i], "useAlpha"))
                                result.mUseAlpha = true;
                            else if (Misc::StringUtils::ciEqual(line.mTokens[i], "usePhysics"))
                                result.mUsePhysics = true;
                            else
                                issue(line, "flag '" + line.mTokens[i] + "' is ignored");
                        }
                    }
                    else
                        issue(line, "key '" + key + "' is ignored");
                    ++mPos;
                }
                ++mPos;
                return result;
            }

            std::vector<Line> mLines;
            std::vector<EffectParseIssue>* mIssues;
            std::size_t mPos = 0;
        };
    }

    float interpolationFactor(Interpolation interpolation, float parm, float age)
    {
        age = std::clamp(age, 0.f, 1.f);
        switch (interpolation)
        {
            case Interpolation::Constant:
                return 0.f;
            case Interpolation::Linear:
                return age;
            case Interpolation::NonLinear:
            {
                const float hold = std::clamp(parm / 100.f, 0.f, 1.f);
                if (age <= hold)
                    return 0.f;
                return hold >= 1.f ? 1.f : (age - hold) / (1.f - hold);
            }
            case Interpolation::Clamp:
            {
                const float reach = std::clamp(parm / 100.f, 0.f, 1.f);
                return age >= reach ? 1.f : age / reach;
            }
        }
        return age;
    }

    float waveFactor(float waves, float age)
    {
        const float s = std::sin(osg::PIf * std::max(1.f, std::round(waves)) * std::clamp(age, 0.f, 1.f));
        return s * s;
    }

    EffectFile parseEffectFile(std::string_view text, std::vector<EffectParseIssue>* issues)
    {
        return Parser(splitLines(text), issues).parse();
    }
}
