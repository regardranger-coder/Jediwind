#ifndef OPENMW_COMPONENTS_JEDIWIND_GHOUL2_ANIMATIONCONFIG_H
#define OPENMW_COMPONENTS_JEDIWIND_GHOUL2_ANIMATIONCONFIG_H

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Ghoul2
{
    /// One named sequence from a Jedi Academy animation.cfg.
    ///
    /// Line format (stated in the retail file's own header comment):
    ///   enum  targetFrame  frameCount  loopFrame  frameSpeed
    /// Retail observations (_humanoid, 1417 sequences): loopFrame is -1 (play
    /// once) or 0 (loop the whole range); it is an offset within the sequence.
    /// A negative frameSpeed (141 sequences) means the range plays backwards.
    struct AnimationSequence
    {
        std::string mName;
        int mFirstFrame = 0;
        int mFrameCount = 0;
        int mLoopFrame = -1;
        int mFrameSpeed = 0; ///< Frames per second; sign selects direction.

        bool loops() const { return mLoopFrame >= 0; }
        bool reversed() const { return mFrameSpeed < 0; }
        float framesPerSecond() const { return static_cast<float>(mFrameSpeed < 0 ? -mFrameSpeed : mFrameSpeed); }
        float durationSeconds() const;
    };

    struct AnimationConfigIssue
    {
        int mLine = 0;
        std::string mMessage;
    };

    class AnimationConfig
    {
    public:
        /// Parses the text. Malformed lines are reported in getIssues() and
        /// skipped rather than aborting the whole file.
        static AnimationConfig parse(std::string_view text);

        const std::vector<AnimationSequence>& getSequences() const { return mSequences; }
        const AnimationSequence* find(std::string_view name) const;
        const std::vector<AnimationConfigIssue>& getIssues() const { return mIssues; }

        /// Reports sequences that reference frames outside [0, frameCount).
        std::vector<std::string> validateAgainst(std::size_t frameCount) const;

    private:
        std::vector<AnimationSequence> mSequences;
        std::map<std::string, std::size_t, std::less<>> mByName; ///< lower-case name -> index
        std::vector<AnimationConfigIssue> mIssues;
    };
}

#endif
