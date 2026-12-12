#include "forceeffects.hpp"

#include <components/misc/strings/algorithm.hpp>

#include <string>
#include <utility>

namespace Jediwind::Effects
{
    void resolveForceShaders(EffectFile& effect)
    {
        constexpr std::pair<std::string_view, std::string_view> images[] = {
            { "gfx/effects/puffdark", "gfx/effects/darkpuff" },
            { "gfx/effects/caustic1", "gfx/effects/caustic2" },
            { "gfx/misc/fxflare", "gfx/misc/flare" },
            // Its own image is force_push, a cloudy puff like this one, but a popular effects pack blacks it out.
            { "gfx/effects/forcePush", "gfx/effects/snowpuff2" },
        };
        for (Primitive& primitive : effect.mPrimitives)
        {
            // The push's blur is coloured so dark that Morrowind's daylight would swallow it.
            for (const std::string& shader : primitive.mShaders)
                if (Misc::StringUtils::ciEqual(shader, "gfx/effects/forcePush"))
                    primitive.mIntensity = { 3.f, 3.f };
            for (std::string& shader : primitive.mShaders)
                for (const auto& [name, image] : images)
                    if (Misc::StringUtils::ciEqual(shader, name))
                    {
                        shader = std::string(image);
                        break;
                    }
        }
    }

    EffectFile forceHealMistEffect()
    {
        EffectFile file;

        // Wide, faint puffs that swell and fade: overlapping, they read as mist.
        Primitive mist;
        mist.mType = PrimitiveType::Particle;
        mist.mTypeName = "Particle";
        mist.mName = "mist";
        mist.mCount = { 4.f, 4.f };
        mist.mLife = { 1100.f, 1700.f };
        mist.mDelay = { 0.f, 100.f };
        mist.mOrigin = { osg::Vec3f(-26.f, -11.f, -11.f), osg::Vec3f(22.f, 11.f, 11.f) };
        mist.mVelocity = { osg::Vec3f(6.f, -3.f, -3.f), osg::Vec3f(14.f, 3.f, 3.f) };
        mist.mRotation = { 0.f, 360.f };
        mist.mRotationDelta = { -25.f, 25.f };
        mist.mAlpha.mStart = { 0.f, 0.f };
        mist.mAlpha.mEnd = { 0.26f, 0.4f };
        mist.mAlpha.mInterpolation = Interpolation::Linear;
        mist.mAlpha.mParm = 1.f;
        mist.mAlpha.mWave = true;
        mist.mSize.mStart = { 12.f, 18.f };
        mist.mSize.mEnd = { 30.f, 42.f };
        mist.mSize.mInterpolation = Interpolation::Linear;
        mist.mRgb.mStart = { osg::Vec3f(0.35f, 0.6f, 1.f), osg::Vec3f(0.5f, 0.75f, 1.f) };
        mist.mRgb.mEnd = { osg::Vec3f(0.2f, 0.45f, 1.f), osg::Vec3f(0.3f, 0.55f, 1.f) };
        mist.mRgb.mInterpolation = Interpolation::Linear;
        mist.mShaders = { "gfx/effects/snowpuff2" };
        file.mPrimitives.push_back(mist);

        // A little of it covers what is behind, so it shows against a bright sky too.
        Primitive veil = mist;
        veil.mName = "veil";
        veil.mCount = { 1.f, 2.f };
        veil.mUseAlpha = true;
        veil.mAlpha.mEnd = { 0.18f, 0.28f };
        file.mPrimitives.push_back(veil);

        // A soft light in it.
        Primitive glow = mist;
        glow.mName = "glow";
        glow.mCount = { 1.f, 1.f };
        glow.mLife = { 700.f, 900.f };
        glow.mOrigin = { osg::Vec3f(-8.f, -2.f, -2.f), osg::Vec3f(10.f, 2.f, 2.f) };
        glow.mAlpha.mEnd = { 0.08f, 0.12f };
        glow.mSize.mStart = { 50.f, 60.f };
        glow.mSize.mEnd = { 60.f, 70.f };
        glow.mShaders = { "gfx/effects/whiteglow" };
        file.mPrimitives.push_back(glow);
        return file;
    }

    BoltColours forceDrainColours()
    {
        return { osg::Vec4f(1.f, 0.35f, 0.3f, 1.f), osg::Vec4f(0.8f, 0.04f, 0.03f, 1.f) };
    }
}
