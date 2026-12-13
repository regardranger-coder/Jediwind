#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_EFFECTSHADER_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_EFFECTSHADER_H

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace VFS
{
    class Manager;
}

namespace Jediwind::Effects
{
    /// How an image is laid over what is behind it.
    enum class ShaderBlend
    {
        Add, ///< adds its light
        Cover, ///< covers by its alpha
    };

    /// What Jediwind reads of one of Jedi Academy's shaders: the image (or the
    /// images it plays through) and the blending of its first stage.
    struct EffectShader
    {
        std::vector<std::string> mImages;
        float mFrameRate = 0.f; ///< images a second, if there are several
        ShaderBlend mBlend = ShaderBlend::Add;
    };

    /// By name, in lower case.
    using EffectShaders = std::map<std::string, EffectShader, std::less<>>;

    /// Reads the shaders of a `.shader` script whose names start with "gfx/": those
    /// effects are drawn with. The first of two with the same name is kept.
    void parseEffectShaders(std::string_view text, EffectShaders& shaders);

    /// All of them from the installed game (jediacademy/shaders/*.shader).
    EffectShaders loadEffectShaders(const VFS::Manager& vfs);

    /// The shader of that name; without one, the name is that of an image which adds its light.
    EffectShader findEffectShader(const EffectShaders& shaders, std::string_view name);
}

#endif
