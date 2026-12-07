#include "saberdefinition.hpp"

#include <components/misc/strings/lower.hpp>

#include <algorithm>
#include <charconv>

namespace Jediwind::Saber
{
    namespace
    {
        struct Token
        {
            std::string mText;
            int mLine = 0;
            bool mQuoted = false;
        };

        std::vector<Token> tokenize(std::string_view text, std::vector<SaberParseIssue>* issues)
        {
            std::vector<Token> tokens;
            int line = 1;
            std::size_t i = 0;
            while (i < text.size())
            {
                const char c = text[i];
                if (c == '\n')
                {
                    ++line;
                    ++i;
                }
                else if (c == ' ' || c == '\t' || c == '\r')
                    ++i;
                else if (text.compare(i, 2, "//") == 0)
                {
                    while (i < text.size() && text[i] != '\n')
                        ++i;
                }
                else if (text.compare(i, 2, "/*") == 0)
                {
                    const std::size_t end = text.find("*/", i + 2);
                    const std::size_t stop = end == std::string_view::npos ? text.size() : end + 2;
                    line += static_cast<int>(std::count(text.begin() + i, text.begin() + stop, '\n'));
                    i = stop;
                }
                else if (c == '{' || c == '}')
                {
                    tokens.push_back({ std::string(1, c), line, false });
                    ++i;
                }
                else if (c == '"')
                {
                    const std::size_t end = text.find_first_of("\"\n", i + 1);
                    if (end == std::string_view::npos || text[end] != '"')
                    {
                        if (issues)
                            issues->push_back({ line, "unterminated string" });
                        const std::size_t stop = end == std::string_view::npos ? text.size() : end;
                        tokens.push_back({ std::string(text.substr(i + 1, stop - i - 1)), line, true });
                        i = stop;
                    }
                    else
                    {
                        tokens.push_back({ std::string(text.substr(i + 1, end - i - 1)), line, true });
                        i = end + 1;
                    }
                }
                else
                {
                    std::size_t end = i;
                    while (end < text.size() && text[end] != ' ' && text[end] != '\t' && text[end] != '\r'
                        && text[end] != '\n' && text[end] != '{' && text[end] != '}' && text[end] != '"'
                        && text.compare(end, 2, "//") != 0 && text.compare(end, 2, "/*") != 0)
                        ++end;
                    tokens.push_back({ std::string(text.substr(i, end - i)), line, false });
                    i = end;
                }
            }
            return tokens;
        }

        bool isBrace(const Token& t, char brace)
        {
            return !t.mQuoted && t.mText.size() == 1 && t.mText[0] == brace;
        }
    }

    std::string_view SaberDefinition::get(std::string_view key) const
    {
        const auto it = mValues.find(key);
        return it == mValues.end() ? std::string_view() : std::string_view(it->second);
    }

    std::optional<float> SaberDefinition::getFloat(std::string_view key) const
    {
        const std::string_view text = get(key);
        if (text.empty())
            return std::nullopt;
        float value = 0.f;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc() || end != text.data() + text.size())
            return std::nullopt;
        return value;
    }

    int SaberDefinition::bladeCount() const
    {
        const auto count = getFloat("numblades");
        if (!count)
            return 1;
        return std::clamp(static_cast<int>(*count), 1, 8);
    }

    float SaberDefinition::bladeLength(int index) const
    {
        if (index > 0)
            if (const auto length = getFloat("saberlength" + std::to_string(index + 1)))
                return *length;
        return getFloat("saberlength").value_or(40.f);
    }

    std::string SaberDefinition::bladeColor(int index) const
    {
        std::string_view color;
        if (index > 0)
            color = get("sabercolor" + std::to_string(index + 1));
        if (color.empty())
            color = get("sabercolor");
        return Misc::StringUtils::lowerCase(color);
    }

    std::vector<SaberDefinition> parseSaberDefinitions(std::string_view text, std::vector<SaberParseIssue>* issues)
    {
        const std::vector<Token> tokens = tokenize(text, issues);
        std::vector<SaberDefinition> result;
        std::size_t i = 0;
        while (i < tokens.size())
        {
            const Token& name = tokens[i];
            if (isBrace(name, '{') || isBrace(name, '}') || i + 1 >= tokens.size() || !isBrace(tokens[i + 1], '{'))
            {
                if (issues)
                    issues->push_back({ name.mLine, "expected a saber name followed by '{', got '" + name.mText + "'" });
                ++i;
                continue;
            }
            SaberDefinition definition;
            definition.mName = Misc::StringUtils::lowerCase(name.mText);
            i += 2;
            bool closed = false;
            while (i < tokens.size())
            {
                const Token& key = tokens[i];
                if (isBrace(key, '}'))
                {
                    closed = true;
                    ++i;
                    break;
                }
                if (isBrace(key, '{'))
                {
                    if (issues)
                        issues->push_back({ key.mLine, "unexpected '{' in saber '" + definition.mName + "'" });
                    break;
                }
                ++i;
                std::string value;
                while (i < tokens.size() && tokens[i].mLine == key.mLine && !isBrace(tokens[i], '}')
                    && !isBrace(tokens[i], '{'))
                {
                    if (!value.empty())
                        value += ' ';
                    value += tokens[i].mText;
                    ++i;
                }
                definition.mValues[Misc::StringUtils::lowerCase(key.mText)] = std::move(value);
            }
            if (closed)
                result.push_back(std::move(definition));
            else if (issues)
                issues->push_back({ name.mLine, "saber '" + definition.mName + "' is not closed" });
        }
        return result;
    }
}
