#include "glafile.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>

#include <components/misc/strings/algorithm.hpp>

namespace Jediwind::Ghoul2
{
    namespace
    {
        // Fixed-size part of a bone record: name[64], flags, parent,
        // BasePose 3x4, BasePoseInverse 3x4, numChildren. Children follow.
        constexpr std::size_t sBoneFixedSize = 64 + 4 + 4 + 48 + 48 + 4;

        Matrix3x4 readMatrix(BinaryView data, std::size_t offset)
        {
            Matrix3x4 m;
            for (std::size_t i = 0; i < 12; ++i)
                m.mValues[i] = data.f32(offset + 4 * i);
            return m;
        }

        std::string where(const std::string& source, std::string_view field)
        {
            return "GLA '" + source + "': " + std::string(field);
        }
    }

    BoneTransform decodeCompressedBone(BinaryView data, std::size_t offset, double* normError)
    {
        data.require(offset, GlaFile::sCompressedBoneSize, "compressed bone");
        const auto component = [&](std::size_t i) { return static_cast<double>(data.u16(offset + 2 * i)); };

        const double w = component(0) / 16383.0 - 2.0;
        const double x = component(1) / 16383.0 - 2.0;
        const double y = component(2) / 16383.0 - 2.0;
        const double z = component(3) / 16383.0 - 2.0;
        const double length = std::sqrt(w * w + x * x + y * y + z * z);
        if (normError)
            *normError = std::abs(length - 1.0);

        BoneTransform result;
        if (length > 1e-6)
            result.mRotation = osg::Quat(x / length, y / length, z / length, w / length);
        result.mTranslation = osg::Vec3f(static_cast<float>(component(4) / 64.0 - 512.0),
            static_cast<float>(component(5) / 64.0 - 512.0), static_cast<float>(component(6) / 64.0 - 512.0));
        return result;
    }

    std::shared_ptr<const GlaFile> GlaFile::parse(BinaryView data, std::string sourceName)
    {
        std::shared_ptr<GlaFile> gla(new GlaFile());
        gla->mSourceName = std::move(sourceName);
        const std::string& src = gla->mSourceName;

        data.require(0, sHeaderSize, where(src, "header"));
        if (data.u32(0) != sIdent)
            throw FormatError(where(src, "not a Ghoul2 animation file (bad identifier)"));
        if (data.i32(4) != sVersion)
            throw FormatError(where(src, "unsupported version " + std::to_string(data.i32(4))));

        gla->mInternalName = data.fixedString(8, 64);
        gla->mScale = data.f32(72);
        const std::size_t frameCount = checkedNonNegative(data.i32(76), where(src, "numFrames"));
        const std::size_t ofsFrames = checkedNonNegative(data.i32(80), where(src, "ofsFrames"));
        const std::size_t boneCount = checkedNonNegative(data.i32(84), where(src, "numBones"));
        const std::size_t ofsPool = checkedNonNegative(data.i32(88), where(src, "ofsCompBonePool"));
        const std::size_t ofsSkel = checkedNonNegative(data.i32(92), where(src, "ofsSkel"));
        const std::size_t ofsEnd = checkedNonNegative(data.i32(96), where(src, "ofsEnd"));

        if (boneCount == 0 || boneCount > sMaxBones)
            throw FormatError(where(src, "implausible bone count " + std::to_string(boneCount)));
        if (frameCount == 0 || frameCount > sMaxFrames)
            throw FormatError(where(src, "implausible frame count " + std::to_string(frameCount)));
        if (ofsEnd > data.size())
            throw FormatError(where(src, "ofsEnd beyond end of data"));
        if (!std::isfinite(gla->mScale) || gla->mScale <= 0.f)
            throw FormatError(where(src, "invalid scale"));

        // Skeleton: an offset table directly after the header; each entry is
        // relative to the table start. ofsSkel addresses the first bone record.
        const std::size_t tableSize = checkedMul(boneCount, 4, where(src, "bone offset table"));
        data.require(sHeaderSize, tableSize, where(src, "bone offset table"));
        if (ofsSkel < sHeaderSize + tableSize)
            throw FormatError(where(src, "ofsSkel overlaps the bone offset table"));

        gla->mBones.resize(boneCount);
        for (std::size_t i = 0; i < boneCount; ++i)
        {
            const std::size_t rel = checkedNonNegative(data.i32(sHeaderSize + 4 * i), where(src, "bone offset"));
            const std::size_t at = sHeaderSize + rel;
            if (at < ofsSkel || at >= ofsFrames)
                throw FormatError(where(src, "bone " + std::to_string(i) + " lies outside the skeleton block"));
            data.require(at, sBoneFixedSize, where(src, "bone record"));

            GlaBone& bone = gla->mBones[i];
            bone.mName = data.fixedString(at, 64);
            bone.mFlags = data.u32(at + 64);
            bone.mParent = data.i32(at + 68);
            bone.mBasePose = readMatrix(data, at + 72);
            bone.mBasePoseInverse = readMatrix(data, at + 120);
            const std::size_t childCount = checkedNonNegative(data.i32(at + 168), where(src, "numChildren"));
            if (childCount > boneCount)
                throw FormatError(where(src, "bone " + bone.mName + " has too many children"));
            data.require(at + sBoneFixedSize, childCount * 4, where(src, "bone children"));
            for (std::size_t c = 0; c < childCount; ++c)
            {
                const std::int32_t child = data.i32(at + sBoneFixedSize + 4 * c);
                if (child < 0 || static_cast<std::size_t>(child) >= boneCount)
                    throw FormatError(where(src, "bone " + bone.mName + " has an invalid child index"));
                bone.mChildren.push_back(child);
            }
            if (bone.mParent < -1 || bone.mParent >= static_cast<int>(boneCount) || bone.mParent == static_cast<int>(i))
                throw FormatError(where(src, "bone " + bone.mName + " has an invalid parent index"));

            const Matrix3x4 product = bone.mBasePose * bone.mBasePoseInverse;
            const Matrix3x4 identity;
            for (std::size_t k = 0; k < 12; ++k)
                gla->mStats.mMaxBasePoseInverseError = std::max(gla->mStats.mMaxBasePoseInverseError,
                    static_cast<double>(std::abs(product.mValues[k] - identity.mValues[k])));
        }

        // Hierarchy must be acyclic and consistent with the children lists.
        // Note: parents may have a *higher* index than their children (retail
        // _humanoid.gla parents its facial bones to bone 52 "face").
        for (std::size_t i = 0; i < boneCount; ++i)
        {
            int cursor = gla->mBones[i].mParent;
            for (std::size_t steps = 0; cursor != -1; ++steps)
            {
                if (steps > boneCount)
                    throw FormatError(where(src, "bone hierarchy contains a cycle"));
                cursor = gla->mBones[cursor].mParent;
            }
            const int parent = gla->mBones[i].mParent;
            if (parent != -1)
            {
                const auto& siblings = gla->mBones[parent].mChildren;
                if (std::find(siblings.begin(), siblings.end(), static_cast<int>(i)) == siblings.end())
                    throw FormatError(where(src, "bone " + gla->mBones[i].mName + " is missing from its parent's children"));
            }
        }

        // Parents-first order (parents may have higher indices than children).
        {
            std::vector<char> placed(boneCount, 0);
            while (gla->mOrder.size() < boneCount)
                for (std::size_t i = 0; i < boneCount; ++i)
                {
                    const int parent = gla->mBones[i].mParent;
                    if (!placed[i] && (parent < 0 || placed[parent]))
                    {
                        placed[i] = 1;
                        gla->mOrder.push_back(static_cast<int>(i));
                    }
                }
        }

        // Frame table: one 24-bit pool index per (frame, bone).
        const std::size_t indexCount = checkedMul(frameCount, boneCount, where(src, "frame table"));
        const std::size_t frameBytes = checkedMul(indexCount, 3, where(src, "frame table"));
        data.require(ofsFrames, frameBytes, where(src, "frame table"));
        if (ofsFrames + frameBytes > ofsPool)
            throw FormatError(where(src, "frame table overlaps the compressed bone pool"));

        if (ofsPool > ofsEnd || (ofsEnd - ofsPool) % sCompressedBoneSize != 0)
            throw FormatError(where(src, "compressed bone pool size is not a multiple of 14 bytes"));
        const std::size_t poolCount = (ofsEnd - ofsPool) / sCompressedBoneSize;
        if (poolCount == 0)
            throw FormatError(where(src, "compressed bone pool is empty"));

        gla->mFrameIndices.resize(indexCount);
        for (std::size_t i = 0; i < indexCount; ++i)
        {
            const std::uint32_t index = data.u24(ofsFrames + 3 * i);
            if (index >= poolCount)
                throw FormatError(where(src, "frame " + std::to_string(i / boneCount) + " bone "
                    + std::to_string(i % boneCount) + " references pool entry " + std::to_string(index) + " of "
                    + std::to_string(poolCount)));
            gla->mFrameIndices[i] = index;
        }

        gla->mPool.resize(poolCount);
        for (std::size_t i = 0; i < poolCount; ++i)
        {
            double normError = 0;
            gla->mPool[i] = decodeCompressedBone(data, ofsPool + i * sCompressedBoneSize, &normError);
            gla->mStats.mMaxQuaternionNormError = std::max(gla->mStats.mMaxQuaternionNormError, normError);
        }
        gla->mStats.mPoolEntries = poolCount;
        gla->mFrameCount = frameCount;
        return gla;
    }

    std::optional<int> GlaFile::findBone(std::string_view name) const
    {
        for (std::size_t i = 0; i < mBones.size(); ++i)
            if (Misc::StringUtils::ciEqual(mBones[i].mName, name))
                return static_cast<int>(i);
        return std::nullopt;
    }

    void GlaFile::sampleSkin(std::size_t frameA, std::size_t frameB, float t, std::span<BoneTransform> out) const
    {
        const std::size_t count = std::min(out.size(), mBones.size());
        for (std::size_t bone = 0; bone < count; ++bone)
        {
            const BoneTransform& a = getSkinTransform(frameA, bone);
            if (frameA == frameB || t <= 0.f)
                out[bone] = a;
            else
                out[bone] = BoneTransform::interpolate(a, getSkinTransform(frameB, bone), t);
        }
    }

    void GlaFile::sampleSkin(std::size_t before, std::size_t frameA, std::size_t frameB, std::size_t after, float t,
        std::span<BoneTransform> out) const
    {
        if (frameA == frameB || t <= 0.f)
            return sampleSkin(frameA, frameA, 0.f, out);
        const std::size_t count = std::min(out.size(), mBones.size());
        for (std::size_t bone = 0; bone < count; ++bone)
            out[bone] = BoneTransform::interpolate(before != frameA ? &getSkinTransform(before, bone) : nullptr,
                getSkinTransform(frameA, bone), getSkinTransform(frameB, bone),
                after != frameB ? &getSkinTransform(after, bone) : nullptr, t);
    }

    void GlaFile::toModelSpace(std::span<const BoneTransform> skin, std::span<Matrix3x4> out) const
    {
        if (skin.size() < mBones.size() || out.size() < mBones.size())
            throw std::runtime_error("GLA model-space conversion needs one transform per bone");
        // Compose the stored transforms down the hierarchy, then apply the bind pose.
        for (int bone : mOrder)
        {
            const int parent = mBones[bone].mParent;
            out[bone] = parent < 0 ? skin[bone].toMatrix() : out[parent] * skin[bone].toMatrix();
        }
        for (std::size_t bone = 0; bone < mBones.size(); ++bone)
            out[bone] = out[bone] * mBones[bone].mBasePose;
    }

    void GlaFile::toLocalSpace(std::span<const Matrix3x4> model, std::span<Matrix3x4> out) const
    {
        const std::size_t count = std::min({ model.size(), out.size(), mBones.size() });
        for (std::size_t bone = 0; bone < count; ++bone)
        {
            const int parent = mBones[bone].mParent;
            out[bone] = parent < 0 ? model[bone] : model[parent].inverse() * model[bone];
        }
    }
}
