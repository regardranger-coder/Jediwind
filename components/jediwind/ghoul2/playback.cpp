#include "playback.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Ghoul2
{
    FrameSample sampleSequence(const AnimationSequence& sequence, double position, double* wrapped)
    {
        const int count = std::max(sequence.mFrameCount, 1);
        double p = std::max(position, 0.0);

        if (p >= count)
        {
            if (sequence.loops() && sequence.mLoopFrame < count)
            {
                const double loopStart = sequence.mLoopFrame;
                const double loopLength = count - loopStart;
                p = loopStart + std::fmod(p - loopStart, loopLength);
            }
            else
                p = count - 1;
        }
        if (wrapped)
            *wrapped = p;

        int indexA = static_cast<int>(std::floor(p));
        float blend = static_cast<float>(p - indexA);
        int indexB = indexA + 1;
        if (indexB >= count)
        {
            if (sequence.loops() && blend > 0.f)
                indexB = sequence.mLoopFrame;
            else
            {
                indexB = indexA;
                blend = 0.f;
            }
        }

        const int loopFrame = sequence.loops() ? std::min(sequence.mLoopFrame, count - 1) : -1;
        // (Frame 0 of a whole loop follows the last frame. A loop with a run-in has the run-in's
        // frame before its first one; which way it was reached is not known here.)
        const int before = indexA > 0 ? indexA - 1 : (loopFrame == 0 ? count - 1 : indexA);
        const int after = indexB + 1 < count ? indexB + 1 : (loopFrame >= 0 ? loopFrame : indexB);

        const auto toLibrary = [&](int local) -> std::size_t {
            const int offset = sequence.reversed() ? count - 1 - local : local;
            return static_cast<std::size_t>(sequence.mFirstFrame + offset);
        };
        return { toLibrary(indexA), toLibrary(indexB), blend, toLibrary(before), toLibrary(after) };
    }

    void SequencePlayer::advance(float seconds)
    {
        if (!mSequence)
            return;
        double next = mPosition + static_cast<double>(seconds) * mSpeed * mSequence->framesPerSecond();
        sampleSequence(*mSequence, next, &next);
        mPosition = next;
    }

    void SequencePlayer::setProgress(float fraction)
    {
        if (!mSequence)
            return;
        const double last = std::max(mSequence->mFrameCount, 1) - 1;
        mPosition = std::clamp(static_cast<double>(fraction), 0.0, 1.0) * last;
    }

    FrameSample SequencePlayer::current() const
    {
        return mSequence ? sampleSequence(*mSequence, mPosition) : FrameSample{};
    }

    bool SequencePlayer::isFinished() const
    {
        return mSequence && !mSequence->loops() && mPosition >= std::max(mSequence->mFrameCount, 1) - 1;
    }
}
