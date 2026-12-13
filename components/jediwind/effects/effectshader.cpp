#include "effectshader.hpp"

#include <components/debug/debuglog.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>
#include <components/vfs/recursivedirectoryiterator.hpp>

#include <charconv>
#include <iterator>

namespace Jediwind::Effects
{
    namespace
    {
        bool isSpace(char c)
        {
            return c == ' ' || c == '\t' || c == '\r';
        }

        /// The words of the next line, without its comment. False at the end of the text.
        bool nextLine(std::string_view& text, std::vector<std::string_view>& words)
        {
            words.clear();
            if (text.empty())
                return false;
            const std::size_t end = text.find('\n');
            std::string_view line = text.substr(0, end);
            text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
            if (const std::size_t comment = line.find("//"); comment != std::string_view::npos)
                line = line.substr(0, comment);
            std::size_t at = 0;
            while (at < line.size())
            {
                if (isSpace(line[at]))
                {
                    ++at;
                    continue;
                }
                std::size_t length = 1;
                // A brace is a word of its own even when it is glued to another.
                if (line[at] != '{' && line[at] != '}')
                    while (at + length < line.size() && !isSpace(line[at + length]) && line[at + length] != '{'
                        && line[at + length] != '}')
                        ++length;
                words.push_back(line.substr(at, length));
                at += length;
            }
            return true;
        }
    }

    void parseEffectShaders(std::string_view text, EffectShaders& shaders)
    {
        const auto is = [](std::string_view word, std::string_view name) {
            return Misc::StringUtils::ciEqual(word, name);
        };
        std::vector<std::string_view> words;
        std::string name;
        EffectShader shader;
        int depth = 0;
        int stage = 0;
        while (nextLine(text, words))
        {
            for (std::size_t i = 0; i < words.size(); ++i)
            {
                const std::string_view word = words[i];
                if (word == "{")
                {
                    if (++depth == 2)
                        ++stage;
                    continue;
                }
                if (word == "}")
                {
                    if (depth > 0 && --depth == 0)
                    {
                        if (!shader.mImages.empty() && Misc::StringUtils::ciStartsWith(name, "gfx/"))
                            shaders.emplace(Misc::StringUtils::lowerCase(name), std::move(shader));
                        shader = EffectShader{};
                        name.clear();
                        stage = 0;
                    }
                    continue;
                }
                if (depth == 0)
                {
                    name = std::string(word);
                    continue;
                }
                if (depth != 2 || stage != 1)
                    break;

                const std::size_t left = words.size() - i - 1;
                if ((is(word, "map") || is(word, "clampmap")) && left >= 1)
                    shader.mImages = { std::string(words[i + 1]) };
                else if ((is(word, "animmap") || is(word, "clampanimmap") || is(word, "oneshotanimmap")) && left >= 2)
                {
                    const std::string_view rate = words[i + 1];
                    std::from_chars(rate.data(), rate.data() + rate.size(), shader.mFrameRate);
                    shader.mImages.clear();
                    for (std::size_t image = i + 2; image < words.size() && words[image] != "}"; ++image)
                        shader.mImages.emplace_back(words[image]);
                }
                else if (is(word, "blendfunc") && left >= 1)
                {
                    const std::string_view source = words[i + 1];
                    const bool alpha = is(source, "blend") || is(source, "GL_SRC_ALPHA");
                    const bool adds = left >= 2 && is(words[i + 2], "GL_ONE");
                    shader.mBlend = alpha && !adds ? ShaderBlend::Cover : ShaderBlend::Add;
                }
                break; // one keyword a line
            }
        }
    }

    EffectShaders loadEffectShaders(const VFS::Manager& vfs)
    {
        EffectShaders result;
        for (const auto& path : vfs.getRecursiveDirectoryIterator("jediacademy/shaders/"))
        {
            if (!Misc::StringUtils::ciEndsWith(path.value(), ".shader"))
                continue;
            const Files::IStreamPtr stream = vfs.get(path);
            const std::string text((std::istreambuf_iterator<char>(*stream)), std::istreambuf_iterator<char>());
            parseEffectShaders(text, result);
        }
        Log(Debug::Verbose) << "Jediwind: read " << result.size() << " of Jedi Academy's effect shaders";
        return result;
    }

    EffectShader findEffectShader(const EffectShaders& shaders, std::string_view name)
    {
        const auto found = shaders.find(Misc::StringUtils::lowerCase(name));
        if (found != shaders.end())
            return found->second;
        EffectShader image;
        image.mImages = { std::string(name) };
        return image;
    }
}
