#include "retargeter.hpp"

#include <components/jediwind/binaryview.hpp>
#include <components/misc/strings/algorithm.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Jediwind::Retarget
{
    namespace
    {
        osg::Quat toQuat(const Matrix3x4& m)
        {
            return rotationOnly(m).toOsg().getRotate();
        }

        osg::Vec3f transformVector(const Matrix3x4& m, const osg::Vec3f& v)
        {
            return rotationOnly(m).transformPoint(v);
        }

        Matrix3x4 basisFromDegrees(float degrees)
        {
            osg::Quat q;
            q.makeRotate(osg::DegreesToRadians(static_cast<double>(degrees)), osg::Vec3d(0, 0, 1));
            return Matrix3x4::fromRotationTranslation(q, {});
        }

        /// Whitespace-separated tokens; "double quoted" tokens may contain spaces.
        std::vector<std::string> tokenize(std::string_view line)
        {
            std::vector<std::string> tokens;
            std::size_t i = 0;
            while (i < line.size())
            {
                while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r'))
                    ++i;
                if (i >= line.size())
                    break;
                std::string token;
                while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r')
                {
                    if (line[i] == '"')
                    {
                        for (++i; i < line.size() && line[i] != '"'; ++i)
                            token += line[i];
                        if (i >= line.size())
                            throw FormatError("unterminated quote in retarget profile");
                        ++i;
                    }
                    else
                        token += line[i++];
                }
                tokens.push_back(std::move(token));
            }
            return tokens;
        }
    }

    Matrix3x4 rotationOnly(const Matrix3x4& m)
    {
        Matrix3x4 r = m;
        r.at(0, 3) = r.at(1, 3) = r.at(2, 3) = 0.f;
        return r;
    }

    Matrix3x4 frameFromAim(const osg::Vec3f& aim, const osg::Vec3f& reference)
    {
        osg::Vec3f x = aim;
        x.normalize();
        osg::Vec3f ref = reference;
        if (std::abs(x * ref) > 0.9f * ref.length())
            ref = std::abs(x.z()) < 0.9f ? osg::Vec3f(0, 0, 1) : osg::Vec3f(1, 0, 0);
        osg::Vec3f z = x ^ ref;
        z.normalize();
        const osg::Vec3f y = z ^ x;
        Matrix3x4 m;
        for (int i = 0; i < 3; ++i)
        {
            m.at(i, 0) = x[i];
            m.at(i, 1) = y[i];
            m.at(i, 2) = z[i];
            m.at(i, 3) = 0.f;
        }
        return m;
    }

    Matrix3x4 blendRigid(const Matrix3x4& a, const Matrix3x4& b, float t)
    {
        if (t >= 1.f)
            return b;
        if (t <= 0.f)
            return a;
        Ghoul2::BoneTransform ta{ toQuat(a), a.translation() };
        Ghoul2::BoneTransform tb{ toQuat(b), b.translation() };
        return Ghoul2::BoneTransform::interpolate(ta, tb, t).toMatrix();
    }

    Matrix3x4 blendRigid(const Matrix3x4& a, const Matrix3x4& b, float t, SteadyBlend& fade)
    {
        if (t <= 0.f || t >= 1.f)
        {
            fade.reset();
            return t <= 0.f ? a : b;
        }
        return fade.blend({ toQuat(a), a.translation() }, { toQuat(b), b.translation() }, t).toMatrix();
    }

    std::optional<int> Skeleton::find(std::string_view name) const
    {
        for (std::size_t i = 0; i < mNames.size(); ++i)
            if (Misc::StringUtils::ciEqual(mNames[i], name))
                return static_cast<int>(i);
        return std::nullopt;
    }

    std::vector<int> Skeleton::topologicalOrder() const
    {
        const std::size_t count = mNames.size();
        std::vector<int> order;
        std::vector<char> state(count, 0); // 0 new, 1 visiting, 2 done
        order.reserve(count);
        for (std::size_t start = 0; start < count; ++start)
        {
            std::vector<int> chain;
            for (int b = static_cast<int>(start); b != -1 && state[b] != 2; b = mParents[b])
            {
                if (b < -1 || b >= static_cast<int>(count) || state[b] == 1)
                    throw std::runtime_error("retarget skeleton has an invalid or cyclic hierarchy");
                state[b] = 1;
                chain.push_back(b);
            }
            for (auto it = chain.rbegin(); it != chain.rend(); ++it)
            {
                state[*it] = 2;
                order.push_back(*it);
            }
        }
        return order;
    }

    void Skeleton::computeModelSpace()
    {
        if (mParents.size() != mNames.size() || mBindLocal.size() != mNames.size())
            throw std::runtime_error("retarget skeleton arrays have mismatched sizes");
        mBindModel.assign(mNames.size(), Matrix3x4{});
        for (int b : topologicalOrder())
            mBindModel[b] = mParents[b] < 0 ? mBindLocal[b] : mBindModel[mParents[b]] * mBindLocal[b];
    }

    Profile Profile::parse(std::string_view text)
    {
        Profile profile;
        int lineNumber = 0;
        std::size_t pos = 0;
        while (pos <= text.size())
        {
            std::size_t end = text.find('\n', pos);
            if (end == std::string_view::npos)
                end = text.size();
            std::string_view line = text.substr(pos, end - pos);
            pos = end + 1;
            ++lineNumber;
            if (const auto hash = line.find('#'); hash != std::string_view::npos)
                line = line.substr(0, hash);
            const auto t = tokenize(line);
            if (t.empty())
                continue;
            const auto fail = [&](const std::string& why) {
                throw FormatError("retarget profile line " + std::to_string(lineNumber) + ": " + why);
            };

            if (t[0] == "profile" && t.size() == 2)
                profile.mName = t[1];
            else if (t[0] == "basis-rotation-z" && t.size() == 2)
                profile.mBasisRotationZDegrees = std::stof(t[1]);
            else if (t[0] == "root" && t.size() == 5)
            {
                profile.mSourceRoot = t[1];
                profile.mTargetRoot = t[2];
                profile.mTargetRootReference = t[3];
                if (t[4] == "none")
                    profile.mRootTranslation = RootTranslation::None;
                else if (t[4] == "vertical")
                    profile.mRootTranslation = RootTranslation::Vertical;
                else if (t[4] == "full")
                    profile.mRootTranslation = RootTranslation::Full;
                else
                    fail("root translation must be none, vertical or full");
            }
            else if (t[0] == "ground" && t.size() == 6)
            {
                profile.mGroundSequence = t[1];
                profile.mSourceFeet = { t[2], t[3] };
                profile.mTargetFeet = { t[4], t[5] };
            }
            else if (t[0] == "aim" && t.size() == 5)
                profile.mBones.push_back({ t[1], t[2], MappingMode::Aim, t[3], t[4] });
            else if (t[0] == "aim" && t.size() == 8 && t[5] == "side")
                profile.mBones.push_back({ t[1], t[2], MappingMode::Aim, t[3], t[4], t[6], t[7] });
            else if (t[0] == "aim" && t.size() == 10 && t[5] == "side") // two twist references
                profile.mBones.push_back(
                    { t[1], t[2], MappingMode::Aim, t[3], t[4], t[6], t[7], {}, t[8], t[9] });
            else if (t[0] == "delta" && t.size() == 3)
                profile.mBones.push_back({ t[1], t[2], MappingMode::Delta, {}, {} });
            else if (t[0] == "orient" && t.size() == 7)
                profile.mBones.push_back({ t[1], t[2], MappingMode::Orient, t[4], {}, t[5], t[6], t[3] });
            else if (t[0] == "level" && t.size() == 5) // orient with world up as the forward line
                profile.mBones.push_back({ t[1], t[2], MappingMode::Orient, {}, {}, t[3], t[4], {} });
            else
                fail("unrecognised directive '" + t[0] + "' with " + std::to_string(t.size() - 1) + " arguments");
        }
        if (profile.mName.empty())
            throw FormatError("retarget profile has no 'profile' line");
        return profile;
    }

    Retargeter::Retargeter(
        const Profile& profile, const Skeleton& source, const Skeleton& target, std::span<const Matrix3x4> groundPose)
        : mBasis(basisFromDegrees(profile.mBasisRotationZDegrees))
        , mBasisInverse(mBasis.inverse())
        , mSource(source)
        , mTarget(target)
        , mOrder(target.topologicalOrder())
        , mBindingOfTarget(target.mNames.size(), -1)
        , mRootTranslation(profile.mRootTranslation)
    {
        const osg::Vec3f forward(0, 1, 0); // shared secondary axis for frame alignment (target coordinates)

        for (const auto& mapping : profile.mBones)
        {
            const auto s = mSource.find(mapping.mSource);
            const auto t = mTarget.find(mapping.mTarget);
            if (!s || !t)
            {
                mUnresolved.push_back(mapping.mSource + " -> " + mapping.mTarget);
                continue;
            }
            if (mBindingOfTarget[*t] != -1)
                throw std::runtime_error("retarget profile '" + profile.mName + "' maps target bone '"
                    + mapping.mTarget + "' twice");

            const Matrix3x4 targetBindRotation = rotationOnly(mTarget.mBindModel[*t]);
            Binding binding{ *s, *t, mapping.mMode, targetBindRotation };
            const auto unresolved = [&](const std::string& why) { mUnresolved.push_back(mapping.mSource + " " + why); };

            // Optional side reference (twist / secondary axis) from source joint positions.
            std::optional<osg::Vec3f> sideBind;
            if (!mapping.mSideA.empty())
            {
                const auto a = mSource.find(mapping.mSideA);
                const auto b = mSource.find(mapping.mSideB);
                if (!a || !b)
                {
                    unresolved("side " + mapping.mSideA + " -> " + mapping.mSideB);
                    continue;
                }
                binding.mSideA = *a;
                binding.mSideB = *b;
                sideBind = sourceDirection(mSource.mBindModel, *a, *b);
                if (sideBind->length2() < 1e-8f)
                {
                    unresolved("has a zero-length side reference");
                    continue;
                }
            }

            if (mapping.mMode == MappingMode::Aim)
            {
                const auto sa = mSource.find(mapping.mSourceAim);
                const auto ta = mTarget.find(mapping.mTargetAim);
                if (!sa || !ta)
                {
                    unresolved("aim " + mapping.mSourceAim + " / " + mapping.mTargetAim);
                    continue;
                }
                const osg::Vec3f sourceAim = sourceDirection(mSource.mBindModel, *s, *sa);
                const osg::Vec3f targetAim
                    = mTarget.mBindModel[*ta].translation() - mTarget.mBindModel[*t].translation();
                if (sourceAim.length2() < 1e-8f || targetAim.length2() < 1e-8f)
                {
                    unresolved("has a zero-length aim");
                    continue;
                }
                // Rest-pose alignment. The target frame follows a source frame whose
                // X axis points at the source child joint and whose secondary axis
                // is the side reference (or twists with the source bone):
                //   R_t = F_s(now) * F_t,bind^-1 * R_t,bind.
                // Joint *positions* drive direction because retail GLA rotations do
                // not carry child joints (see docs/jediwind/formats.md, "continuity").
                const osg::Vec3f reference = sideBind ? *sideBind : forward;
                const Matrix3x4 sourceFrame = frameFromAim(sourceAim, reference);
                binding.mOffset = frameFromAim(targetAim, reference).inverse() * targetBindRotation;
                binding.mSourceAim = *sa;
                binding.mTwistReference = osg::Vec3f(sourceFrame.at(0, 1), sourceFrame.at(1, 1), sourceFrame.at(2, 1));
                if (!mapping.mSideA2.empty())
                {
                    const auto a2 = mSource.find(mapping.mSideA2);
                    const auto b2 = mSource.find(mapping.mSideB2);
                    if (!a2 || !b2 || !sideBind)
                    {
                        unresolved("side " + mapping.mSideA2 + " -> " + mapping.mSideB2);
                        continue;
                    }
                    const osg::Vec3f side2Bind = sourceDirection(mSource.mBindModel, *a2, *b2);
                    if (side2Bind.length2() < 1e-8f)
                    {
                        unresolved("has a zero-length second side reference");
                        continue;
                    }
                    binding.mSideA2 = *a2;
                    binding.mSideB2 = *b2;
                    binding.mOffset2 = frameFromAim(targetAim, side2Bind).inverse() * targetBindRotation;
                }
            }
            else if (mapping.mMode == MappingMode::Orient)
            {
                // "level" mappings have no forward joints: world up is used instead,
                // so only the heading of the side line is transferred.
                const bool level = mapping.mForwardFrom.empty() && mapping.mSourceAim.empty();
                const auto from = level ? std::optional<int>(-1) : mSource.find(mapping.mForwardFrom);
                const auto to = level ? std::optional<int>(-1) : mSource.find(mapping.mSourceAim);
                if (!from || !to || !sideBind)
                {
                    unresolved("orient " + mapping.mForwardFrom + " -> " + mapping.mSourceAim);
                    continue;
                }
                const osg::Vec3f forwardBind
                    = level ? osg::Vec3f(0, 0, 1) : sourceDirection(mSource.mBindModel, *from, *to);
                if (forwardBind.length2() < 1e-8f)
                {
                    unresolved("has a zero-length forward reference");
                    continue;
                }
                // R_t = F_s(now) * F_s(bind)^-1 * R_t,bind: the rotation change of a
                // position-built source frame, applied to the target's own bind pose.
                binding.mForwardFrom = *from;
                binding.mSourceAim = *to;
                binding.mOffset = frameFromAim(forwardBind, *sideBind).inverse() * targetBindRotation;
            }
            mBindingOfTarget[*t] = static_cast<int>(mBindings.size());
            mBindings.push_back(binding);
        }

        if (profile.mSourceRoot.empty())
            mRootTranslation = RootTranslation::None; // profile declares no root line
        if (mRootTranslation != RootTranslation::None)
        {
            const auto s = mSource.find(profile.mSourceRoot);
            const auto t = mTarget.find(profile.mTargetRoot);
            const auto ref = mTarget.find(profile.mTargetRootReference);
            if (s && t && ref && std::abs(mSource.mBindModel[*s].translation().z()) > 1e-3f)
            {
                mSourceRoot = *s;
                mTargetRoot = *t;
                // Limb-length compensation for root motion: scale by relative hip height.
                mRootScale = mTarget.mBindModel[*ref].translation().z() / mSource.mBindModel[*s].translation().z();
                // With a ground pose, heights count from the floor on both
                // skeletons, and the source floor is the animations' floor:
                // the retail Jedi Academy bind pose stands about 27 units above
                // it, which read as a deep crouch (actors sank waist-deep).
                if (!profile.mGroundSequence.empty() && groundPose.size() == mSource.mNames.size())
                {
                    const auto sl = mSource.find(profile.mSourceFeet[0]);
                    const auto sr = mSource.find(profile.mSourceFeet[1]);
                    const auto tl = mTarget.find(profile.mTargetFeet[0]);
                    const auto tr = mTarget.find(profile.mTargetFeet[1]);
                    if (sl && sr && tl && tr)
                    {
                        const auto floorOf = [](std::span<const Matrix3x4> model, int a, int b) {
                            return std::min(model[a].translation().z(), model[b].translation().z());
                        };
                        const float sourceBindFloor = floorOf(mSource.mBindModel, *sl, *sr);
                        const float targetBindFloor = floorOf(mTarget.mBindModel, *tl, *tr);
                        const float sourceHip = mSource.mBindModel[*s].translation().z() - sourceBindFloor;
                        const float targetHip = mTarget.mBindModel[*ref].translation().z() - targetBindFloor;
                        if (sourceHip > 1e-3f && targetHip > 1e-3f)
                        {
                            mSourceGroundShift = floorOf(groundPose, *sl, *sr) - sourceBindFloor;
                            mSourceFloor = floorOf(groundPose, *sl, *sr);
                            mRootScale = targetHip / sourceHip;
                        }
                    }
                    else
                        mUnresolved.push_back("ground feet");
                }
            }
            else
            {
                mUnresolved.push_back("root " + profile.mSourceRoot + " -> " + profile.mTargetRoot);
                mRootTranslation = RootTranslation::None;
            }
        }
    }

    void Retargeter::apply(std::span<const Matrix3x4> sourceModel, Pose& pose, float weight,
        std::span<const float> boneWeights, std::span<SteadyBlend> blends) const
    {
        if (!blends.empty() && blends.size() != mTarget.mNames.size())
            throw std::runtime_error("retarget blends do not match the target skeleton");
        if (!boneWeights.empty() && boneWeights.size() != mTarget.mNames.size())
            throw std::runtime_error("retarget bone weights do not match the target skeleton");
        if (pose.mLocal.size() != mTarget.mNames.size())
            throw std::runtime_error("retarget pose size does not match the target skeleton");
        if (sourceModel.size() != mSource.mNames.size())
            throw std::runtime_error("retarget source sample does not match the source skeleton");

        std::vector<Matrix3x4> model(mTarget.mNames.size());
        for (int b : mOrder)
        {
            const int parent = mTarget.mParents[b];
            const Matrix3x4 parentModel = parent < 0 ? Matrix3x4{} : model[parent];
            Matrix3x4 local = pose.mLocal[b];
            const float boneWeight = boneWeights.empty() ? weight : weight * boneWeights[b];

            if (const int k = mBindingOfTarget[b]; k >= 0)
            {
                const Binding& binding = mBindings[k];
                const auto rotationDelta = [&] {
                    const Matrix3x4 delta = rotationOnly(sourceModel[binding.mSource])
                        * rotationOnly(mSource.mBindModel[binding.mSource]).inverse();
                    return mBasis * delta * mBasisInverse;
                };
                Matrix3x4 targetModelRotation = binding.mOffset;
                if (binding.mMode == MappingMode::Aim)
                {
                    const osg::Vec3f aim = sourceDirection(sourceModel, binding.mSource, binding.mSourceAim);
                    const osg::Vec3f twist = binding.mSideA >= 0
                        ? sourceDirection(sourceModel, binding.mSideA, binding.mSideB)
                        : transformVector(rotationDelta(), binding.mTwistReference);
                    if (aim.length2() > 1e-8f)
                    {
                        targetModelRotation = frameFromAim(aim, twist) * binding.mOffset;
                        if (binding.mSideA2 >= 0)
                        {
                            // sin^2 of each reference's angle to the aim: 0 when parallel.
                            const auto conditioning = [&](const osg::Vec3f& side) {
                                const float denominator = aim.length2() * side.length2();
                                return denominator > 1e-12f ? (aim ^ side).length2() / denominator : 0.f;
                            };
                            const osg::Vec3f side2 = sourceDirection(sourceModel, binding.mSideA2, binding.mSideB2);
                            const float w1 = conditioning(twist);
                            const float w2 = conditioning(side2);
                            const Matrix3x4 second = frameFromAim(aim, side2) * binding.mOffset2;
                            targetModelRotation
                                = blendRigid(targetModelRotation, second, w1 + w2 > 1e-6f ? w2 / (w1 + w2) : 0.5f);
                        }
                    }
                }
                else if (binding.mMode == MappingMode::Orient)
                {
                    const osg::Vec3f forwardNow = binding.mForwardFrom < 0
                        ? osg::Vec3f(0, 0, 1)
                        : sourceDirection(sourceModel, binding.mForwardFrom, binding.mSourceAim);
                    const osg::Vec3f sideNow = sourceDirection(sourceModel, binding.mSideA, binding.mSideB);
                    if (forwardNow.length2() > 1e-8f)
                        targetModelRotation = frameFromAim(forwardNow, sideNow) * binding.mOffset;
                }
                else
                    targetModelRotation = rotationDelta() * binding.mOffset;
                Matrix3x4 desired = rotationOnly(parentModel).inverse() * targetModelRotation;
                desired.at(0, 3) = local.at(0, 3);
                desired.at(1, 3) = local.at(1, 3);
                desired.at(2, 3) = local.at(2, 3);
                local = blends.empty() ? blendRigid(local, desired, boneWeight)
                                       : blendRigid(local, desired, boneWeight, blends[b]);
            }

            if (b == mTargetRoot)
            {
                osg::Vec3f motion = transformVector(mBasis,
                    sourceModel[mSourceRoot].translation() - mSource.mBindModel[mSourceRoot].translation());
                motion.z() -= mSourceGroundShift; // the basis turns about Z: heights are unchanged
                motion *= mRootScale * boneWeight;
                if (mRootTranslation == RootTranslation::Vertical)
                    motion = osg::Vec3f(0, 0, motion.z());
                const osg::Vec3f localMotion = transformVector(rotationOnly(parentModel).inverse(), motion);
                local.at(0, 3) += localMotion.x();
                local.at(1, 3) += localMotion.y();
                local.at(2, 3) += localMotion.z();
            }

            pose.mLocal[b] = local;
            model[b] = parentModel * local;
        }
    }

    osg::Vec3f Retargeter::sourceDirection(std::span<const Matrix3x4> sourceModel, int a, int b) const
    {
        return transformVector(mBasis, sourceModel[b].translation() - sourceModel[a].translation());
    }

    osg::Vec3f Retargeter::toTargetDirection(const osg::Vec3f& sourceDirection) const
    {
        return transformVector(mBasis, sourceDirection);
    }

    osg::Vec3f Retargeter::toSourceDirection(const osg::Vec3f& targetDirection) const
    {
        return transformVector(mBasisInverse, targetDirection);
    }

    Matrix3x4 Retargeter::sourceToTargetPlacement() const
    {
        Matrix3x4 placement = mBasis;
        for (int row = 0; row < 3; ++row)
            for (int column = 0; column < 3; ++column)
                placement.at(row, column) *= mRootScale;
        // The basis turns about Z, so the floor stays a height.
        placement.at(2, 3) = -mSourceFloor * mRootScale;
        return placement;
    }

    std::vector<int> Retargeter::drivenBones() const
    {
        std::vector<int> result;
        for (const auto& binding : mBindings)
            result.push_back(binding.mTarget);
        if (mTargetRoot >= 0 && mBindingOfTarget[mTargetRoot] < 0)
            result.push_back(mTargetRoot);
        return result;
    }
}
