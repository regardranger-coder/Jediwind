#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_SABERLOCK_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_SABERLOCK_H

#include "saberchain.hpp"
#include "saberstyle.hpp"

#include <optional>
#include <string>

namespace Jediwind::Combat
{
    /// The two kinds of saber lock in Jedi Academy's animation names: blades
    /// crossed high and pushed (`T`), or blades bound low and circling (`S`).
    enum class LockKind
    {
        Top,
        Circle,
    };

    /// Top when both swings started high (top or a top corner), else circle.
    LockKind lockKind(Quadrant firstFrom, Quadrant secondFrom);

    /// Weapon family in lock names: "S" for the single-blade styles, "ST" for
    /// the staff, empty when the style cannot lock.
    std::string_view lockFamily(SaberStyle style);

    /// BOTH_LK_<own>_<other>_<T|S>_L_<n>: the struggle pose of one side. Its
    /// first frame has the blade pushed forward (winning), its last pushed
    /// back over the shoulder (losing). `second` picks the other side (n = 2)
    /// when both families are the same; mixed pairs each use their own n = 1.
    std::string lockSequence(SaberStyle own, SaberStyle other, LockKind kind, bool second);

    /// BOTH_LK_<own>_<other>_<T|S>_SB_1_<W|L>: the side that won breaks through,
    /// the other is thrown back.
    std::string lockBreakSequence(SaberStyle own, SaberStyle other, LockKind kind, bool won);

    /// How often an NPC pushes in a lock, presses a second: 2.5 for a novice
    /// up to 4.5 for a master of its weapon (`skill` 0..100).
    float lockPressRate(float skill);

    /// One side's strength in a lock (Jediwind design): weapon skill plus a
    /// fifth of Strength and a tenth of Luck, times the fatigue term (0..1).
    float lockPower(float weaponSkill, float strength, float luck, float fatigueTerm);

    /// The struggle. The position runs from -1 (the second side has won) to
    /// +1 (the first side has won). Each frame it drifts toward the stronger
    /// side, and each attack press pushes it toward the presser. At
    /// sMaxTime the side ahead wins (a dead heat goes to the stronger side,
    /// then to the first).
    class SaberLock
    {
    public:
        static constexpr float sDriftPerSecond = 0.35f; ///< at full power advantage
        static constexpr float sPushPerPress = 0.1f;
        static constexpr float sMaxTime = 5.f;

        SaberLock(float firstPower, float secondPower);

        /// Advances by `dt` seconds with `firstPresses` and `secondPresses`
        /// attack presses since the last update.
        void update(float dt, unsigned firstPresses, unsigned secondPresses);

        float getPosition() const { return mPosition; }
        float getTime() const { return mTime; }
        /// 0: the first side won, 1: the second; nullopt while it goes on.
        std::optional<int> getWinner() const { return mWinner; }

        /// Progress of each side's struggle pose (0 = pushing forward, 1 =
        /// pushed back).
        float firstPoseProgress() const { return (1.f - mPosition) * 0.5f; }
        float secondPoseProgress() const { return (1.f + mPosition) * 0.5f; }

    private:
        float mBias = 0.f; ///< -1..1, positive when the first side is stronger
        float mPosition = 0.f;
        float mTime = 0.f;
        std::optional<int> mWinner;
    };
}

#endif
