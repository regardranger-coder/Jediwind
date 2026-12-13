#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_SWINGMOTION_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_SWINGMOTION_H

#include "saberstyle.hpp"

#include <osg/Quat>
#include <osg/Vec3f>

#include <array>

namespace Jediwind::Combat
{
    // Procedural swing motion (Jediwind design, third person only). Jedi Academy's swings stay
    // the backbone; two things bend each one a little, so that no two swings from the same
    // side look the same:
    //  - a variation rolled per swing: the arms and the blade turn a few degrees about the
    //    chest, the torso leans and twists, the swing plays a little faster or slower;
    //  - a blade with weight: the authored blade is a target that a simulated one follows on
    //    a spring, lagging when the swing speeds up and running on when it stops.
    // Retarget::SceneDriver applies both to the Jedi Academy pose before it is retargeted.

    /// What one swing does differently from its sequence. Angles in radians, about the
    /// actor's own axes; all zero and speed 1 is the sequence as authored.
    struct SwingVariation
    {
        float mTilt = 0.f; ///< arms and blade about the forward axis: the swing's plane tilts
        float mYaw = 0.f; ///< arms and blade about the vertical: the cut lands further left or right
        float mPitch = 0.f; ///< arms and blade about the side axis: the cut goes higher or lower
        float mLean = 0.f; ///< chest about the side axis: leaning into the swing or away
        float mTwist = 0.f; ///< chest about the vertical: more or less shoulder in it
        float mSpeed = 1.f; ///< playback speed factor

        bool isNone() const
        {
            return mTilt == 0.f && mYaw == 0.f && mPitch == 0.f && mLean == 0.f && mTwist == 0.f;
        }
    };

    /// The most a variation may be at scale 1 in the medium style (radians; speed as a fraction).
    inline constexpr float sSwingTiltSpan = 0.16f; // 9 degrees
    inline constexpr float sSwingYawSpan = 0.12f; // 7 degrees
    inline constexpr float sSwingPitchSpan = 0.10f; // 6 degrees
    inline constexpr float sSwingLeanSpan = 0.09f; // 5 degrees
    inline constexpr float sSwingTwistSpan = 0.09f; // 5 degrees
    inline constexpr float sSwingSpeedSpan = 0.07f;

    /// How much of the spans a style uses: heavy swings wander more than quick ones.
    float swingVariationFactor(SaberStyle style);

    /// A variation from six rolls, each 0..1 (0.5 is no change). `scale` is the "swing
    /// variation" setting (0 turns it off); `fatigue` is the fighter's fatigue left, 0..1:
    /// a tired arm is less exact (up to half as much again when spent).
    SwingVariation rollSwingVariation(SaberStyle style, const std::array<float, 6>& rolls, float scale, float fatigue);

    /// How the blade follows the hand's intent: a spring of `mFrequency` (Hz) and
    /// `mDamping` (ratio; under 1 runs on past the target), whose offset from the authored
    /// blade never passes `mMaxAngle` (radians; 0: no weight, the blade is where the
    /// sequence has it). The wrist gives `mWristShare` of the offset again to the blade alone.
    struct BladeWeight
    {
        float mFrequency = 0.f;
        float mDamping = 1.f;
        float mMaxAngle = 0.f;
        float mWristShare = 0.f;

        bool isNone() const { return !(mMaxAngle > 0.f) || !(mFrequency > 0.f); }
    };

    /// The style's blade (Jediwind design): fast 9 Hz, 9 degrees at most; medium 7 Hz, 12;
    /// strong 5 Hz, 16, and it runs on furthest; staff and dual between fast and medium.
    /// `scale` is the "blade weight" setting (0: none; more is heavier: slower and further).
    /// A tired arm (`fatigue` 0..1 left) holds the blade less firmly: down to 0.75 of the frequency.
    BladeWeight bladeWeight(SaberStyle style, float scale, float fatigue);

    /// The simulated blade direction. It lives in a frame that does not turn with the
    /// fighter (the world), so turning on the spot drags the blade too.
    class BladeInertia
    {
    public:
        /// Forgets the blade: the next update starts at its target, at rest.
        void reset() { mStarted = false; }
        /// The target is about to jump for a reason that is not motion (a new sequence, which
        /// blends in by itself): the next update carries the blade's offset and its speed
        /// relative to the target over to the new target instead of chasing the jump.
        void rebase() { mRebase = true; }
        bool isStarted() const { return mStarted; }

        /// Steps the blade `seconds` on toward `target` (a direction; need not be unit) and
        /// returns the rotation that turns the target onto where the blade is shown, never
        /// further than the weight's most. The limit is soft: the offset eases into it.
        osg::Quat update(const osg::Vec3f& target, float seconds, const BladeWeight& weight);

        /// The simulated direction (unit), for tests.
        const osg::Vec3f& getDirection() const { return mDirection; }

    private:
        static constexpr float sStep = 1.f / 240.f; ///< longest integration step, seconds
        static constexpr float sLongestFrame = 0.25f; ///< a longer gap starts anew

        bool mStarted = false;
        bool mRebase = false;
        osg::Vec3f mTarget; ///< last frame's, unit
        osg::Vec3f mDirection; ///< unit
        osg::Vec3f mVelocity; ///< of mDirection, per second (tangent)
        osg::Vec3f mTargetVelocity; ///< of mTarget last frame
    };

    /// The rotation `turn` scaled so that its angle eases into `limit` (radians): small
    /// turns pass almost unchanged, large ones approach the limit and never pass it.
    osg::Quat softLimit(const osg::Quat& turn, float limit);
}

#endif
