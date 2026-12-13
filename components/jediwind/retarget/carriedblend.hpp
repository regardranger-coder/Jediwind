#ifndef OPENMW_COMPONENTS_JEDIWIND_RETARGET_CARRIEDBLEND_H
#define OPENMW_COMPONENTS_JEDIWIND_RETARGET_CARRIEDBLEND_H

#include <components/jediwind/ghoul2/transform.hpp>

#include <osg/Quat>
#include <osg/Vec3f>

namespace Jediwind::Retarget
{
    using Ghoul2::BoneTransform;

    /// How a bone moves relative to its parent.
    struct Momentum
    {
        osg::Vec3f mTurn; ///< axis times radians per second, in the parent's frame
        osg::Vec3f mMove; ///< units per second
    };

    /// The motion that takes `before` to `now` in `seconds` (more than 0), the short way round.
    Momentum measureMomentum(const BoneTransform& before, const BoneTransform& now, float seconds);

    /// `rotation` turned on by `turn` (axis times radians, in the parent's frame).
    osg::Quat turnedBy(const osg::Quat& rotation, const osg::Vec3f& turn);

    /// A blend between two poses that both move. The way round is chosen when the blend
    /// begins (the shorter) and kept until it is over: later the shorter way can change sides,
    /// and the bone would be thrown across.
    class SteadyBlend
    {
    public:
        /// `amount` (0..1) of the way from `from` to `to`. At either end the blend is over.
        BoneTransform blend(const BoneTransform& from, const BoneTransform& to, float amount);
        /// What is blended to (or from) is another animation now: choose again.
        void reset() { mHasAway = false; }

    private:
        osg::Quat mAway; ///< from the one to the other, last time
        bool mHasAway = false;
    };

    /// A saber's turn in the hand, from frame to frame. The shortest turn to where it points
    /// spins about the blade when that passes the hand's far side. By itself nobody sees that,
    /// but in a fade it would swing the blade: while something blends, the turn goes on from the
    /// last one by the least that points the blade right.
    class SteadyAim
    {
    public:
        /// `aim`: the turn to point +Y right. `settled`: nothing blends, so its own roll
        /// about the blade may come back, unseen.
        osg::Quat follow(const osg::Quat& aim, bool settled, float seconds);
        /// Another animation: take its turn as it is.
        void reset() { mHasLast = false; }

    private:
        static constexpr float sRollSeconds = 0.1f; ///< time constant of the roll coming back
        osg::Quat mLast;
        bool mHasLast = false;
    };

    /// One bone's blend from the pose on screen into a new animation. What it blends from is
    /// not frozen: it goes on the way it was moving and runs down. With a blend curve that
    /// starts and ends flat the bone then neither stops dead when the new animation
    /// begins nor jumps in speed when the blend is over.
    class CarriedBlend
    {
    public:
        /// How long the old motion lasts: after this many seconds a third of its speed is left.
        static constexpr float sRunDownSeconds = 0.05f;
        /// The furthest the old motion turns the bone on (radians); approached softly.
        static constexpr float sMostTurn = 0.6f;

        /// `share`: how much of the motion goes on (0: a blow stopped it).
        void start(const BoneTransform& from, const Momentum& momentum, float share = 1.f);

        /// What is blended from, `seconds` after the start.
        BoneTransform carried(float seconds) const;

        /// The blend `seconds` after the start, `amount` (0..1, eased by the caller) of the way
        /// to `target`.
        BoneTransform blend(const BoneTransform& target, float seconds, float amount);

    private:
        BoneTransform mFrom;
        osg::Vec3f mTurnLeft; ///< how far the old motion turns the bone on in all
        osg::Vec3f mMoveLeft;
        SteadyBlend mWay;
    };
}

#endif
