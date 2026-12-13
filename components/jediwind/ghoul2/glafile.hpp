#ifndef OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLAFILE_H
#define OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLAFILE_H

#include "transform.hpp"

#include <components/jediwind/binaryview.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Ghoul2
{
    struct GlaBone
    {
        std::string mName;
        std::uint32_t mFlags = 0;
        int mParent = -1; ///< Index into GlaFile::getBones(), -1 for the root.
        Matrix3x4 mBasePose; ///< Bind pose, model space.
        Matrix3x4 mBasePoseInverse; ///< As stored on disk.
        std::vector<int> mChildren;
    };

    /// Diagnostics gathered while decoding; useful for retail validation.
    struct GlaDecodeStats
    {
        std::size_t mPoolEntries = 0;
        double mMaxQuaternionNormError = 0; ///< Before renormalisation.
        double mMaxBasePoseInverseError = 0; ///< max |BasePose * BasePoseInverse - I|.
    };

    /// Immutable, decoded Ghoul2 animation library (".gla", format version 6).
    ///
    /// Each (frame, bone) pair references one entry of a shared pool of
    /// compressed transforms. A decoded entry C is the bone's *skinning*
    /// transform: it maps bind-pose model-space points to animated
    /// model-space points. Hence the animated model-space bone frame is
    /// C * BasePose. This was established empirically against retail
    /// _humanoid.gla (see docs/jediwind/formats.md), not copied from any
    /// implementation.
    ///
    /// Instances are shared between all actors; they hold no playback state.
    class GlaFile
    {
    public:
        static constexpr std::uint32_t sIdent = 0x41474C32; ///< "2LGA" read little-endian.
        static constexpr std::int32_t sVersion = 6;
        static constexpr std::size_t sHeaderSize = 100;
        static constexpr std::size_t sCompressedBoneSize = 14;
        static constexpr std::size_t sMaxBones = 1024;
        static constexpr std::size_t sMaxFrames = 1u << 22;

        /// Parses and fully validates a GLA image. Throws FormatError.
        static std::shared_ptr<const GlaFile> parse(BinaryView data, std::string sourceName);

        const std::string& getSourceName() const { return mSourceName; }
        const std::string& getInternalName() const { return mInternalName; }
        float getScale() const { return mScale; }
        std::size_t getFrameCount() const { return mFrameCount; }
        std::size_t getBoneCount() const { return mBones.size(); }
        const std::vector<GlaBone>& getBones() const { return mBones; }
        std::optional<int> findBone(std::string_view name) const;
        const GlaDecodeStats& getStats() const { return mStats; }

        /// Decoded skinning transform of `bone` at integer `frame`.
        const BoneTransform& getSkinTransform(std::size_t frame, std::size_t bone) const
        {
            return mPool[mFrameIndices[frame * mBones.size() + bone]];
        }

        /// Skinning transforms for every bone, interpolated between integer
        /// frames frameA and frameB (both must be < getFrameCount()).
        void sampleSkin(std::size_t frameA, std::size_t frameB, float t, std::span<BoneTransform> out) const;

        /// The same along a curve that also heeds the frame before frameA and the one after
        /// frameB (frameA or frameB itself: there is none).
        void sampleSkin(std::size_t before, std::size_t frameA, std::size_t frameB, std::size_t after, float t,
            std::span<BoneTransform> out) const;

        /// Model-space bone frames from the stored transforms. Each stored transform
        /// is relative to its parent's: C_b = C_parent * T_b, model_b = C_b * BasePose_b
        /// (retail check: a run cycle swings the thigh 85 deg with rigid limbs; read
        /// as absolute, limbs barely moved, see docs/jediwind/formats.md).
        void toModelSpace(std::span<const BoneTransform> skin, std::span<Matrix3x4> out) const;

        /// Parent-relative bone frames from model-space frames.
        void toLocalSpace(std::span<const Matrix3x4> model, std::span<Matrix3x4> out) const;

    private:
        GlaFile() = default;

        std::string mSourceName;
        std::string mInternalName;
        float mScale = 1.f;
        std::size_t mFrameCount = 0;
        std::vector<GlaBone> mBones;
        std::vector<std::uint32_t> mFrameIndices; ///< frame * boneCount + bone -> pool index
        std::vector<int> mOrder; ///< bones ordered so that parents come before children
        std::vector<BoneTransform> mPool;
        GlaDecodeStats mStats;
    };

    /// Dequantisation of one 14-byte compressed bone (seven little-endian
    /// uint16: quaternion w, x, y, z then translation x, y, z).
    /// Scales were chosen by minimising unit-norm error over the retail pool:
    /// rotation = v / 16383 - 2, translation = v / 64 - 512.
    BoneTransform decodeCompressedBone(BinaryView data, std::size_t offset, double* normError = nullptr);
}

#endif
