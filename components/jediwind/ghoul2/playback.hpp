#ifndef OPENMW_COMPONENTS_JEDIWIND_GHOUL2_PLAYBACK_H
#define OPENMW_COMPONENTS_JEDIWIND_GHOUL2_PLAYBACK_H

#include "animationconfig.hpp"

#include <cstddef>

namespace Jediwind::Ghoul2
{
    /// Two absolute library frames and a blend factor between them, with the frames
    /// on either side of them, which give the curve through them its direction.
    struct FrameSample
    {
        std::size_t mFrameA = 0;
        std::size_t mFrameB = 0;
        float mBlend = 0.f;
        std::size_t mFrameBefore = 0; ///< before mFrameA; mFrameA itself where the sequence starts
        std::size_t mFrameAfter = 0; ///< after mFrameB; mFrameB itself where the sequence ends
    };

    /// Maps a position measured in frames from the start of a sequence
    /// (0 <= position, fractional allowed) to absolute library frames,
    /// honouring looping and reverse playback. Returns the clamped/wrapped
    /// position through `wrapped` when non-null.
    FrameSample sampleSequence(const AnimationSequence& sequence, double position, double* wrapped = nullptr);

    /// Mutable per-actor playback cursor. It references immutable sequence
    /// data and owns nothing shared, so any number of actors can play the
    /// same library independently.
    class SequencePlayer
    {
    public:
        SequencePlayer() = default;
        explicit SequencePlayer(const AnimationSequence& sequence, float speed = 1.f)
            : mSequence(&sequence)
            , mSpeed(speed)
        {
        }

        /// Advances by `seconds` of game time.
        void advance(float seconds);

        FrameSample current() const;
        bool isFinished() const;
        double getPosition() const { return mPosition; }
        const AnimationSequence* getSequence() const { return mSequence; }
        void setSpeed(float speed) { mSpeed = speed; }
        /// Jumps to `fraction` (0..1, clamped) of the way through the sequence.
        void setProgress(float fraction);

    private:
        const AnimationSequence* mSequence = nullptr;
        float mSpeed = 1.f;
        double mPosition = 0; ///< Frames since start, already wrapped/clamped.
    };
}

#endif
