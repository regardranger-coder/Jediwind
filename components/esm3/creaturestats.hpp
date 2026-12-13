#ifndef OPENMW_ESM_CREATURESTATS_H
#define OPENMW_ESM_CREATURESTATS_H

#include <array>
#include <map>
#include <string>
#include <vector>

#include "statstate.hpp"

#include "components/esm/defs.hpp"

#include "activespells.hpp"
#include "aisequence.hpp"
#include "components/esm/attr.hpp"
#include "components/esm/refid.hpp"
#include "magiceffects.hpp"
#include "spellstate.hpp"
#include "timestamp.hpp"

namespace ESM
{
    class ESMReader;
    class ESMWriter;

    // format 0, saved games only
    struct CreatureStats
    {
        struct CorprusStats
        {
            std::array<int32_t, Attribute::Length> mWorsenings;
            TimeStamp mNextWorsening;
        };

        std::array<StatState<float>, Attribute::Length> mAttributes;
        std::array<StatState<float>, 3> mDynamic;

        MagicEffects mMagicEffects;

        AiSequence::AiSequence mAiSequence;

        bool mHasAiSettings;
        std::array<StatState<int>, 4> mAiSettings;

        std::map<SummonKey, int> mSummonedCreatureMap;
        std::multimap<ESM::RefId, RefNum> mSummonedCreatures;
        std::vector<int> mSummonGraveyard;

        TimeStamp mTradeTime;
        int32_t mGoldPool;
        int32_t mActorId;

        enum Flags
        {
            Dead = 0x0001,
            DeathAnimationFinished = 0x0002,
            Died = 0x0004,
            Murdered = 0x0008,
            TalkedTo = 0x0010,
            Alarmed = 0x0020,
            Attacked = 0x0040,
            Knockdown = 0x0080,
            KnockdownOneFrame = 0x0100,
            KnockdownOverOneFrame = 0x0200,
            HitRecovery = 0x0400,
            Block = 0x0800,
            RecalcDynamicStats = 0x1000
        };
        bool mDead;
        bool mDeathAnimationFinished;
        bool mDied;
        bool mMurdered;
        bool mTalkedTo;
        bool mAlarmed;
        bool mAttacked;
        bool mKnockdown;
        bool mKnockdownOneFrame;
        bool mKnockdownOverOneFrame;
        bool mHitRecovery;
        bool mBlock;
        uint32_t mMovementFlags;
        float mFallHeight;
        ESM::RefId mLastHitObject;
        ESM::RefId mLastHitAttemptObject;
        bool mRecalcDynamicStats;
        int32_t mDrawState;
        int8_t mDeathAnimation;
        TimeStamp mTimeOfDeath;
        int32_t mLevel;
        bool mMissingACDT;
        /// Jediwind: limbs a saber took off (saber gore), 0 none.
        uint32_t mJediwindSevered = 0;
        /// Jediwind: the death sequence a dead actor lies in, empty none, and where the
        /// points of its body rest (x, y, z each, world space), empty unknown.
        std::string mJediwindDeath;
        std::vector<float> mJediwindBody;
        /// Jediwind: one segment's part in a cut a blade made through the body: the
        /// segment's first bone, the bone the cut's plane is fixed to (empty: the
        /// whole segment is gone), the plane in that bone's frame, and which sides stay.
        struct JediwindCutPart
        {
            std::string mBone;
            std::string mReference;
            float mPlane[4] = { 0.f, 0.f, 0.f, 0.f };
            bool mKeepFront = false;
            bool mKeepBack = false;
        };
        /// Jediwind: the cuts made through the body, oldest first.
        std::vector<std::vector<JediwindCutPart>> mJediwindCuts;

        std::map<ESM::RefId, CorprusStats> mCorprusSpells;
        SpellState mSpells;
        ActiveSpells mActiveSpells;

        /// Initialize to default state
        void blank();

        void load(ESMReader& esm);
        void save(ESMWriter& esm) const;
    };
}

#endif
