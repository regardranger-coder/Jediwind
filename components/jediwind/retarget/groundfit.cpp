#include "groundfit.hpp"

#include <osg/Math>
#include <osg/Quat>

#include <algorithm>
#include <cmath>

namespace Jediwind::Retarget
{
    namespace
    {
        constexpr float sMaxBodyTilt = 35.f * float(osg::PI) / 180.f;
        constexpr float sMaxLimbBend = 45.f * float(osg::PI) / 180.f;
        /// A hand or foot higher than this above the floor in the flat pose is
        /// raised (a kick, an arm thrown up), not resting: it is not bent down.
        constexpr float sRestingHeight = 25.f;
        /// The body counts as fully down once the pelvis has dropped this share
        /// of its standing height.
        constexpr float sDownDrop = 0.6f;

        osg::Quat limitAngle(const osg::Quat& rotation, float maxAngle, float weight)
        {
            double angle;
            osg::Vec3d axis;
            rotation.getRotate(angle, axis);
            if (angle > osg::PI)
                angle -= 2 * osg::PI;
            angle = std::clamp<double>(angle, -maxAngle, maxAngle) * weight;
            return osg::Quat(angle, axis);
        }

        /// Rotation `rotation` about point `pivot`, then a shift by `shift`.
        Matrix3x4 rotateAbout(const osg::Quat& rotation, const osg::Vec3f& pivot, const osg::Vec3f& shift = {})
        {
            return Matrix3x4::fromRotationTranslation(rotation, pivot - rotation * pivot + shift);
        }

        void computeModel(const Skeleton& target, const GroundFitBones& bones, std::span<const Matrix3x4> local,
            std::vector<Matrix3x4>& model)
        {
            model.resize(local.size());
            for (int b : bones.mOrder)
            {
                const int parent = target.mParents[b];
                model[b] = parent < 0 ? local[b] : model[parent] * local[b];
            }
        }

        /// Replaces bone `b`'s model transform by `change * model[b]`.
        void applyModelChange(const Skeleton& target, std::span<Matrix3x4> local, const std::vector<Matrix3x4>& model,
            int b, const Matrix3x4& change)
        {
            const Matrix3x4 moved = change * model[b];
            const int parent = target.mParents[b];
            local[b] = parent < 0 ? moved : model[parent].inverse() * moved;
        }
    }

    osg::Vec2f GroundGrid::samplePoint(int i, int j)
    {
        const float half = (sSize - 1) * 0.5f;
        return { (i - half) * sSpacing, (j - half) * sSpacing };
    }

    void GroundGrid::set(int i, int j, std::optional<float> height)
    {
        mHeights[j * sSize + i] = height.value_or(0.f);
    }

    float GroundGrid::heightAt(float x, float y) const
    {
        const float half = (sSize - 1) * 0.5f;
        const float fx = std::clamp(x / sSpacing + half, 0.f, float(sSize - 1));
        const float fy = std::clamp(y / sSpacing + half, 0.f, float(sSize - 1));
        const int i = std::min(int(fx), sSize - 2);
        const int j = std::min(int(fy), sSize - 2);
        const float tx = fx - i;
        const float ty = fy - j;
        const auto at = [&](int a, int b) { return mHeights[b * sSize + a]; };
        return (at(i, j) * (1 - tx) + at(i + 1, j) * tx) * (1 - ty)
            + (at(i, j + 1) * (1 - tx) + at(i + 1, j + 1) * tx) * ty;
    }

    std::optional<GroundFitBones> findGroundFitBones(const Skeleton& target)
    {
        GroundFitBones bones;
        const auto find = [&](std::string_view name, int& out) {
            const auto index = target.find(name);
            out = index ? *index : -1;
            return index.has_value();
        };
        if (!find("Bip01", bones.mTop) || !find("Bip01 Pelvis", bones.mPelvis) || !find("Bip01 Head", bones.mHead))
            return std::nullopt;
        const std::array<std::array<std::string_view, 2>, 4> limbs{ { { "Bip01 L Thigh", "Bip01 L Foot" },
            { "Bip01 R Thigh", "Bip01 R Foot" }, { "Bip01 L UpperArm", "Bip01 L Hand" },
            { "Bip01 R UpperArm", "Bip01 R Hand" } } };
        for (std::size_t l = 0; l < limbs.size(); ++l)
            if (!find(limbs[l][0], bones.mLimbs[l][0]) || !find(limbs[l][1], bones.mLimbs[l][1]))
                bones.mLimbs[l] = { -1, -1 };
        bones.mOrder = target.topologicalOrder();
        return bones;
    }

    void fitToGround(const Skeleton& target, const GroundFitBones& bones, std::span<Matrix3x4> local,
        const std::function<float(float x, float y)>& heightAt, float weight)
    {
        if (weight <= 0.f)
            return;
        std::vector<Matrix3x4> flat;
        computeModel(target, bones, local, flat);

        // How far down the body is: nothing while standing, all once lying.
        const float standing = target.mBindModel[bones.mPelvis].translation().z();
        if (standing <= 0.f)
            return;
        const osg::Vec3f pelvis = flat[bones.mPelvis].translation();
        const float down = std::clamp((standing - pelvis.z()) / (standing * sDownDrop), 0.f, 1.f);
        const float amount = weight * down * down * (3.f - 2.f * down);
        if (amount <= 0.f)
            return;

        // The body: tilt it to the slope under it, about the middle of the trunk.
        const osg::Vec3f head = flat[bones.mHead].translation();
        const osg::Vec3f middle = (pelvis + head) * 0.5f;
        osg::Vec2f along(head.x() - pelvis.x(), head.y() - pelvis.y());
        const float span = along.normalize();
        if (span < 1.f)
            along.set(0.f, 1.f);
        const osg::Vec2f across(along.y(), -along.x());
        const float reach = 30.f;
        // Along the trunk, the ground under the head against under the pelvis;
        // across it, the ground either side of the middle.
        const float slopeAlong = span >= reach
            ? (heightAt(head.x(), head.y()) - heightAt(pelvis.x(), pelvis.y())) / span
            : (heightAt(middle.x() + along.x() * reach, middle.y() + along.y() * reach)
                  - heightAt(middle.x() - along.x() * reach, middle.y() - along.y() * reach))
                / (2 * reach);
        const float slopeAcross = (heightAt(middle.x() + across.x() * reach, middle.y() + across.y() * reach)
                                      - heightAt(middle.x() - across.x() * reach, middle.y() - across.y() * reach))
            / (2 * reach);
        const osg::Vec2f gradient = along * slopeAlong + across * slopeAcross;
        osg::Vec3f normal(-gradient.x(), -gradient.y(), 1.f);
        normal.normalize();
        osg::Quat tilt;
        tilt.makeRotate(osg::Vec3f(0, 0, 1), normal);
        tilt = limitAngle(tilt, sMaxBodyTilt, amount);
        const float ground = heightAt(middle.x(), middle.y());
        // (On the pelvis: the root over it is drawn as Morrowind has it.)
        applyModelChange(target, local, flat, bones.mPelvis,
            rotateAbout(tilt, osg::Vec3f(middle.x(), middle.y(), 0.f), osg::Vec3f(0, 0, ground * amount)));

        // The limbs: a hand or foot resting on the floor stays on the ground.
        std::vector<Matrix3x4> model;
        computeModel(target, bones, local, model);
        for (const auto& [upper, end] : bones.mLimbs)
        {
            if (upper < 0 || end < 0)
                continue;
            const float clearance = flat[end].translation().z();
            if (clearance > sRestingHeight)
                continue;
            const osg::Vec3f joint = model[upper].translation();
            const osg::Vec3f tip = model[end].translation();
            const osg::Vec3f limb = tip - joint;
            const float length = limb.length();
            osg::Vec2f outward(limb.x(), limb.y());
            const float outwardLength = outward.normalize();
            if (length < 1.f || outwardLength < 1.f)
                continue;
            const float wanted = heightAt(tip.x(), tip.y()) + std::max(clearance, 0.f);
            const float rise = std::clamp(limb.z() + (wanted - tip.z()), -0.95f * length, 0.95f * length);
            const float flatLength = std::sqrt(length * length - rise * rise);
            const osg::Vec3f bent(outward.x() * flatLength, outward.y() * flatLength, rise);
            osg::Quat bend;
            bend.makeRotate(limb, bent);
            bend = limitAngle(bend, sMaxLimbBend, amount);
            applyModelChange(target, local, model, upper, rotateAbout(bend, joint));
        }
    }
}
