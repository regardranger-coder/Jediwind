#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_TRUEBALANCE_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_TRUEBALANCE_H

namespace Jediwind::Combat
{
    /// True Balance, Jediwind's own: the player spends the whole Force pool and the
    /// world all but stops, while they go on as fast as ever. Then time picks up again.
    struct TrueBalanceRules
    {
        float mDuration = 10.f; ///< seconds the world is held, as the player lives them
        float mWorldRate = 0.05f; ///< how fast the world runs meanwhile
        float mSlowing = 0.25f; ///< seconds it takes to slow down, before that
        float mResuming = 1.2f; ///< and to come back to speed, after it

        static constexpr float sShortest = 1.f;
        static constexpr float sLongest = 60.f;
        static constexpr float sSlowest = 0.01f;
    };

    /// The share of the pool that counts as full (it is compared after rounding on the HUD).
    inline constexpr float sBalanceFullForce = 0.99f;
    bool canStartTrueBalance(float force, float forceMax);

    class TrueBalance
    {
    public:
        /// Out of range values are brought into it.
        void start(const TrueBalanceRules& rules);
        void stop() { mActive = false; }
        /// `seconds` of the player's time.
        void update(float seconds);

        bool isActive() const { return mActive; } ///< until the world is back to speed
        /// Until the world starts to pick up speed: nothing smokes yet.
        bool isHeld() const { return mActive && mTime < mRules.mSlowing + mRules.mDuration; }
        float getTimeLeft() const; ///< seconds until that
        /// How fast the world runs now, 1 without it.
        float getWorldRate() const;
        float getLength() const { return mRules.mSlowing + mRules.mDuration + mRules.mResuming; }
        const TrueBalanceRules& getRules() const { return mRules; }

    private:
        TrueBalanceRules mRules;
        float mTime = 0.f;
        bool mActive = false;
    };
}

#endif
