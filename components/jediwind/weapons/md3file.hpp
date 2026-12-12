#ifndef OPENMW_COMPONENTS_JEDIWIND_WEAPONS_MD3FILE_H
#define OPENMW_COMPONENTS_JEDIWIND_WEAPONS_MD3FILE_H

#include <components/jediwind/binaryview.hpp>

#include <osg/Matrixf>
#include <osg/Vec2f>
#include <osg/Vec3f>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Weapons
{
    /// A Quake III MD3 model, the format of Jedi Academy's first-person weapon
    /// models (models/weapons2/<gun>/<gun>.md3, their barrels and the
    /// <gun>_hand.md3 that places them in view). Vertex-animated: every frame
    /// has its own vertices and its own tags. Layout in docs/jediwind/formats.md.
    struct Md3Tag
    {
        std::string mName; ///< lower case: "tag_flash", "tag_weapon", "tag_barrel"
        osg::Vec3f mOrigin;
        std::array<osg::Vec3f, 3> mAxis; ///< where the tag's forward, left and up point

        /// The matrix that takes a point of what hangs on the tag into the model.
        osg::Matrixf matrix() const;
    };

    struct Md3Vertex
    {
        osg::Vec3f mPosition;
        osg::Vec3f mNormal;
    };

    struct Md3Surface
    {
        std::string mName;
        std::string mShader; ///< the first shader: a texture path, usually ending in ".tga"
        std::vector<std::array<std::uint32_t, 3>> mTriangles;
        std::vector<osg::Vec2f> mTexCoords; ///< one for each vertex, origin top left
        std::vector<std::vector<Md3Vertex>> mFrames; ///< [frame][vertex]
    };

    class Md3File
    {
    public:
        /// Throws FormatError for anything that is not a well-formed MD3. `name` is for messages.
        static Md3File parse(BinaryView data, std::string_view name);

        std::size_t frameCount() const { return mFrameCount; }
        const std::vector<Md3Surface>& surfaces() const { return mSurfaces; }
        /// The tags of a frame.
        const std::vector<Md3Tag>& tags(std::size_t frame = 0) const { return mTags.at(frame); }
        /// A tag of a frame by name (any case), or nullptr.
        const Md3Tag* findTag(std::string_view name, std::size_t frame = 0) const;

    private:
        std::size_t mFrameCount = 0;
        std::vector<std::vector<Md3Tag>> mTags; ///< [frame][tag]
        std::vector<Md3Surface> mSurfaces;
    };

    /// A unit normal from MD3's two-byte latitude and longitude.
    osg::Vec3f decodeMd3Normal(std::uint16_t encoded);
}

#endif
