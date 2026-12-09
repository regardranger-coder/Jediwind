#ifndef OPENMW_COMPONENTS_JEDIWIND_RETARGET_GROUNDFIT_H
#define OPENMW_COMPONENTS_JEDIWIND_RETARGET_GROUNDFIT_H

#include <components/jediwind/retarget/retargeter.hpp>

#include <osg/Vec2f>

#include <array>
#include <functional>
#include <optional>
#include <span>

namespace Jediwind::Retarget
{
    /// Ground heights around a body in the target skeleton's model space (+Z
    /// up, the feet at z = 0 when standing), on a square grid centred on the
    /// model origin. Sampled once and read many times.
    class GroundGrid
    {
    public:
        static constexpr int sSize = 9;
        static constexpr float sSpacing = 25.f;

        /// Where sample (i, j) is taken, in model space.
        static osg::Vec2f samplePoint(int i, int j);
        /// A height for sample (i, j), or nullopt where nothing was found.
        void set(int i, int j, std::optional<float> height);
        void clear() { mValid = false; }
        bool isValid() const { return mValid; }
        void markValid() { mValid = true; }
        /// Bilinear height; outside the grid the nearest edge. Samples with no
        /// ground count as z = 0 (the ground the animation was made for).
        float heightAt(float x, float y) const;

    private:
        std::array<float, sSize * sSize> mHeights{};
        bool mValid = false;
    };

    /// Bones the ground fit moves, found by Morrowind's names.
    struct GroundFitBones
    {
        int mTop = -1; ///< moved as a whole (Bip01)
        int mPelvis = -1;
        int mHead = -1;
        /// Each limb bends at its first bone so its last one reaches the ground.
        std::array<std::array<int, 2>, 4> mLimbs{}; ///< {thigh, foot}, {upper arm, hand}
        std::vector<int> mOrder; ///< parents before children
    };
    std::optional<GroundFitBones> findGroundFitBones(const Skeleton& target);

    /// Lays a pose made for flat ground (z = 0) onto the ground `heightAt`
    /// describes: the body tilts to the slope under it and drops or rises to
    /// it, then each leg and arm that rests on the floor bends at the hip or
    /// shoulder to keep its hand or foot on the ground. Takes effect as the
    /// body goes down (by how far the pelvis sits below its standing height),
    /// so standing poses are untouched. `local` is parent-relative, one per
    /// target bone.
    void fitToGround(const Skeleton& target, const GroundFitBones& bones, std::span<Matrix3x4> local,
        const std::function<float(float x, float y)>& heightAt, float weight);
}

#endif
