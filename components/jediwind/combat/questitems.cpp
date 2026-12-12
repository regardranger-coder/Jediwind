#include "questitems.hpp"

#include <components/misc/strings/lower.hpp>

#include <string>

namespace Jediwind::Combat
{
    namespace
    {
        bool isNameChar(char c)
        {
            const unsigned char u = static_cast<unsigned char>(c);
            return (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') || u == '_' || u >= 0x80;
        }
    }

    bool scriptLineUsesItem(std::string_view line, std::string_view lowerId)
    {
        if (lowerId.empty())
            return false;
        // A comment runs from a semicolon outside quotes to the end of the line.
        bool quoted = false;
        std::size_t end = line.size();
        for (std::size_t i = 0; i < line.size(); ++i)
        {
            if (line[i] == '"')
                quoted = !quoted;
            else if (line[i] == ';' && !quoted)
            {
                end = i;
                break;
            }
        }
        const std::string lower = Misc::StringUtils::lowerCase(line.substr(0, end));
        bool named = false;
        for (std::size_t at = lower.find(lowerId); at != std::string::npos; at = lower.find(lowerId, at + 1))
        {
            const std::size_t after = at + lowerId.size();
            const bool quotedName = at > 0 && lower[at - 1] == '"' && after < lower.size() && lower[after] == '"';
            // Unquoted, a name ends at a space; quoted, it is the whole of what is between the quotes
            // ("daedric long bow" does not name "long bow").
            const bool bareName = (at == 0 || (!isNameChar(lower[at - 1]) && lower[at - 1] != '"'))
                && (after >= lower.size() || (!isNameChar(lower[after]) && lower[after] != '"'))
                && lowerId.find(' ') == std::string_view::npos;
            if (quotedName || bareName)
            {
                named = true;
                break;
            }
        }
        if (!named)
            return false;
        return lower.find("additem") == std::string::npos;
    }

    bool scriptUsesItem(std::string_view text, std::string_view lowerId)
    {
        std::size_t start = 0;
        while (start <= text.size())
        {
            std::size_t end = text.find('\n', start);
            if (end == std::string_view::npos)
                end = text.size();
            if (scriptLineUsesItem(text.substr(start, end - start), lowerId))
                return true;
            start = end + 1;
        }
        return false;
    }
}
