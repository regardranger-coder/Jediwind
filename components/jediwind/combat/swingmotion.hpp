#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_SWINGMOTION_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_SWINGMOTION_H

#include "bladeclash.hpp"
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
    // A third comes from outside the swing: what the blade runs into (a blade, a shield, a
    // body, a wall) gives it a real impulse, worked out from how fast the two met, and the
    // arm gives way on a spring of its own (BladeRecoil).
    // Retarget::SceneDriver applies all three to the Jedi Academy pose before it is retargeted.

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

    /// How far a swing is bent up or down to follow the view (Jedi Academy's: all the way, spread
    /// over the spine), from the view's pitch; radians, positive looking down.
    inline constexpr float sMostSwingPitch = 0.9f;
    float swingViewPitch(float viewPitch);
    /// The shares of it that the lower and upper back and the chest take.
    inline constexpr std::array<float, 3> sSwingPitchShares{ 0.4f, 0.4f, 0.2f };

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

    // ---- Contacts. All in the world: positions in game units, speeds per second. ----

    /// What a blade and the arm behind it weigh against another (medium is 1).
    float bladeMass(SaberStyle style);

    /// How fast the point of a blade nearest `at` moved over the last `seconds`.
    osg::Vec3f bladePointVelocity(
        const BladeSegment& previous, const BladeSegment& current, const osg::Vec3f& at, float seconds);

    /// The changes of velocity two things in contact give each other.
    struct ContactKnock
    {
        osg::Vec3f mFirst;
        osg::Vec3f mSecond;
        float mClosing = 0.f; ///< how fast they met along the normal
    };
    /// An impulse along `normal` (either way round; need not be unit) that stops two things
    /// closing in on each other and throws them apart at `restitution` of the speed they met
    /// at, shared out by their masses. A mass of 0 cannot be moved (a wall).
    ContactKnock contactKnock(const osg::Vec3f& firstVelocity, float firstMass, const osg::Vec3f& secondVelocity,
        float secondMass, const osg::Vec3f& normal, float restitution);

    /// The direction two crossed blades push each other in: square to both. Blades that lie
    /// along each other push straight against the speed `relative` they met at.
    osg::Vec3f crossedBladesNormal(const BladeSegment& a, const BladeSegment& b, const osg::Vec3f& relative);

    /// A contact never spins a blade faster than this (radians per second).
    inline constexpr float sMostKnockSpin = 14.f;
    /// The spin about `pivot` (the chest; radians per second) that gives a blade the change of
    /// velocity `knock` at `contact`, easing into sMostKnockSpin.
    osg::Vec3f knockSpin(const osg::Vec3f& contact, const osg::Vec3f& pivot, const osg::Vec3f& knock);

    /// How springy each contact is.
    inline constexpr float sBladeRestitution = 0.35f;
    inline constexpr float sShieldRestitution = 0.2f;
    inline constexpr float sWallRestitution = 0.15f;
    /// A guard is braced: it counts for this much more than a blade in mid-swing.
    inline constexpr float sGuardBrace = 1.6f;

    /// A blade going into flesh, at `speed` and lying along `along`: it bites, losing some of its
    /// speed, and what it meets inside turns it a little out of its plane, one way or the other by
    /// `roll` (-1 to 1), so no two cuts run the same; `turn` times as far. A heavy blade is
    /// bothered less.
    osg::Vec3f fleshKnock(const osg::Vec3f& speed, const osg::Vec3f& along, float mass, float roll, float turn = 1.f);
    inline constexpr float sFleshDrag = 0.2f; ///< share of the speed lost as it bites
    inline constexpr float sFleshTurn = 0.22f; ///< most sideways speed, as a share of the blade's
    /// A special move always runs the same until it meets a body, so that turns it further.
    inline constexpr float sSpecialFleshTurn = 2.f;

    /// How fast a swing goes on while its blade is inside a body (1: as fast as ever). `scale` is
    /// the "blade contact" setting. Medium 0.7, strong 0.8, fast 0.6.
    float fleshRate(float mass, float scale);
    /// A blade slower than this (units per second) only rests against a body: it does not bite yet.
    inline constexpr float sSlowestBite = 150.f;
    /// The longest a body holds a swing back, seconds.
    inline constexpr float sLongestFleshDrag = 0.3f;

    /// The arm's spring after a knock: how firmly it takes the blade back, and how far it gives.
    struct RecoilSpring
    {
        float mFrequency = 5.5f; ///< Hz
        float mDamping = 0.6f; ///< ratio
        float mMaxAngle = 0.38f; ///< radians
    };
    RecoilSpring recoilSpring(SaberStyle style);

    /// How far contacts have knocked a blade (with the arms) off where the pose has it: a turn
    /// about the chest, in the world, that springs back to nothing by itself.
    class BladeRecoil
    {
    public:
        void reset();
        /// A knock: `spin` (radians per second, about the world's axes) on top of what is left
        /// of earlier ones, together never faster than sMostKnockSpin.
        void strike(const osg::Vec3f& spin, const RecoilSpring& spring);
        void update(float seconds);
        bool isActive() const { return mActive; }
        /// Never further than the spring's most.
        osg::Quat getTurn() const;

    private:
        bool mActive = false;
        RecoilSpring mSpring;
        osg::Vec3f mTurn; ///< axis times angle
        osg::Vec3f mSpin; ///< its speed
    };

    /// The rotation `turn` scaled so that its angle eases into `limit` (radians): small
    /// turns pass almost unchanged, large ones approach the limit and never pass it.
    osg::Quat softLimit(const osg::Quat& turn, float limit);
}

#endif
