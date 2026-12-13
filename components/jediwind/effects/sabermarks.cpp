#include "sabermarks.hpp"

#include <components/jediwind/saber/sabermodel.hpp>
#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/Fog>
#include <osg/Material>
#include <osg/PolygonOffset>
#include <osg/Transform>
#include <osgUtil/CullVisitor>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace Jediwind::Effects
{
    namespace
    {
        constexpr float sScale = Saber::sJediAcademyToMorrowind;
        /// Jedi Academy's strip reaches this far to every side, in its units.
        constexpr float sRadius = 0.65f * sScale;
        /// Off the surface, against rounding; the polygon offset does the rest.
        constexpr float sLift = 0.08f;
        /// Triangles turned further from the mark than this would smear it.
        constexpr float sFacing = 0.1f;
        /// Where the two ends face this differently, the strip goes round a corner.
        constexpr float sCorner = 0.95f;
        /// Strips that turn by more than a right angle overlap instead of being mitred (what they
        /// run past their ends would not reach the mitre): the length of the sum of their directions.
        constexpr float sSharpest = 1.4f;
        constexpr int sFadeLevels = 16;
        /// Jedi Academy shows the middle of its images across the strip: about this much either side.
        constexpr float sImageHalf = 0.65f * 0.175f;
        /// How much of the strip's half width, at its edge, fades into the surface.
        constexpr float sSoftEdge = 0.4f;
        /// How many of the marks made last may be the one a new strip goes on from.
        constexpr std::size_t sJoinSearch = 32;
        /// Solid things are drawn in bin 0, water in 9 and see-through things, blades' glow too, in 10.
        constexpr int sBurnBin = 7;
        constexpr int sGlowBin = 8;
        constexpr int sBlendedBin = 10;
        /// The vertices are moved nearer the node's origin once they are this far from it.
        constexpr float sAnchorReach = 4096.f;

        osg::Vec4f sample(const osg::Image& image, int s, float v)
        {
            const float row = std::clamp(v * image.t() - 0.5f, 0.f, static_cast<float>(image.t() - 1));
            const int low = static_cast<int>(row);
            const int high = std::min(low + 1, image.t() - 1);
            return osg::Vec4f(image.getColor(s, low)) * (static_cast<float>(high) - row + (high == low ? 1.f : 0.f))
                + osg::Vec4f(image.getColor(s, high)) * (row - static_cast<float>(low));
        }

        /// The part of one of Jedi Academy's images that a strip shows, going softly over to `nothing`
        /// (what leaves the surface as it is) at the strip's edges. Below it `levels` - 1 copies, each
        /// nearer to `nothing`: the burn multiplies what is under it by twice its value, so no vertex
        /// colour can fade it, and a fading mark goes from one copy to the next.
        osg::ref_ptr<osg::Texture2D> makeStripImage(
            const osg::ref_ptr<osg::Texture2D>& texture, float nothing, int levels)
        {
            if (texture == nullptr || texture->getImage() == nullptr)
                return nullptr;
            const osg::Image& source = *texture->getImage();
            if (source.s() <= 0 || source.t() <= 0)
                return nullptr;
            const int rows = std::clamp(static_cast<int>(source.t() * sImageHalf * 2.f), 32, 128);
            osg::ref_ptr<osg::Image> image = new osg::Image;
            image->allocateImage(source.s(), rows * levels, 1, GL_RGBA, GL_UNSIGNED_BYTE);
            for (int t = 0; t < rows; ++t)
            {
                const float across = ((t + 0.5f) / rows - 0.5f) * 2.f; // -1 to 1
                float edge = std::clamp((1.f - std::abs(across)) / sSoftEdge, 0.f, 1.f);
                edge = edge * edge * (3.f - 2.f * edge);
                for (int s = 0; s < source.s(); ++s)
                {
                    const osg::Vec4f from = sample(source, s, 0.5f + across * sImageHalf);
                    for (int level = 0; level < levels; ++level)
                    {
                        const float left = edge * (1.f - static_cast<float>(level) / levels);
                        osg::Vec4f color(0.f, 0.f, 0.f, 1.f);
                        for (int c = 0; c < 3; ++c)
                            color[c] = nothing + (from[c] - nothing) * left;
                        image->setColor(color, s, level * rows + t);
                    }
                }
            }
            osg::ref_ptr<osg::Texture2D> result = new osg::Texture2D(image);
            result->setResizeNonPowerOfTwoHint(false);
            result->setFilter(osg::Texture::MIN_FILTER, osg::Texture::LINEAR_MIPMAP_LINEAR);
            result->setFilter(osg::Texture::MAG_FILTER, osg::Texture::LINEAR);
            result->setMaxAnisotropy(8.f);
            // Mirrored along the stroke, so the image never breaks off however long that gets.
            result->setWrap(osg::Texture::WRAP_S, osg::Texture::MIRROR);
            result->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
            return result;
        }

        /// Cuts a polygon to the side of a plane where position[axis] * side <= limit.
        void clip(std::vector<osg::Vec3f>& polygon, int axis, float side, float limit)
        {
            std::vector<osg::Vec3f> kept;
            kept.reserve(polygon.size() + 1);
            for (std::size_t i = 0; i < polygon.size(); ++i)
            {
                const osg::Vec3f& one = polygon[i];
                const osg::Vec3f& next = polygon[(i + 1) % polygon.size()];
                const float here = limit - one[axis] * side;
                const float there = limit - next[axis] * side;
                if (here >= 0.f)
                    kept.push_back(one);
                if ((here >= 0.f) != (there >= 0.f))
                    kept.push_back(one + (next - one) * (here / (here - there)));
            }
            polygon = std::move(kept);
        }

        /// Sorts a layer among the see-through things as if it were where the drawable it lies on
        /// is sorted, only a little nearer, so that it is drawn right after that.
        class SortAfter : public osg::DrawableCullCallback
        {
        public:
            explicit SortAfter(float nearer)
                : mNearer(nearer)
            {
            }

            bool cull(osg::NodeVisitor* nv, osg::Drawable* drawable, osg::RenderInfo*) const override
            {
                osgUtil::CullVisitor* cv = nv->asCullVisitor();
                if (cv == nullptr)
                    return false;
                const osg::BoundingBox& box = drawable->getBoundingBox();
                if (!box.valid() || cv->isCulled(box))
                    return true;
                osg::RefMatrix* matrix = cv->getModelViewMatrix();
                const double depth = -(osg::Vec3d(mCentre) * *matrix).z();
                cv->pushStateSet(drawable->getStateSet());
                cv->addDrawableAndDepth(drawable, matrix, static_cast<float>(depth) - mNearer);
                cv->popStateSet();
                return true;
            }

            osg::Vec3f mCentre; ///< in the layer's frame
            float mNearer;
        };

        osg::Matrixd placeOf(const osg::Node& node)
        {
            const osg::NodePathList paths = node.getParentalNodePaths();
            return paths.empty() ? osg::Matrixd::identity() : osg::computeLocalToWorld(paths.front());
        }

        bool sameMatrix(const osg::Matrixd& a, const osg::Matrixd& b)
        {
            for (int i = 0; i < 16; ++i)
                if (std::abs(a.ptr()[i] - b.ptr()[i]) > 1e-5)
                    return false;
            return true;
        }
    }

    float SaberMarks::getRadius()
    {
        return sRadius;
    }

    float SaberMarks::getDepth(float length)
    {
        // Enough for a surface that bulges between the two ends, but no more than Jedi
        // Academy's 20 units, so that little of what lies behind the surface is marked too.
        return std::min(6.f + length * 0.5f, 20.f * sScale);
    }

    SaberMarks::SaberMarks(osg::ref_ptr<osg::Texture2D> burn, osg::ref_ptr<osg::Texture2D> glow,
        std::size_t capacity, const Timing& timing)
        : mNode(new osg::MatrixTransform)
        , mCapacity(std::max<std::size_t>(capacity, 1))
        , mTiming(timing)
    {
        osg::StateSet* state = mNode->getOrCreateStateSet();
        // AutoDepth follows the renderer's reversed-Z setting; a plain osg::Depth would fail every test there.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        const float nearer = SceneUtil::AutoDepth::isReversed() ? 1.f : -1.f;
        state->setAttributeAndModes(new osg::PolygonOffset(nearer, nearer * 2.f));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        // Neither layer is lit: the burn changes what is already lit, the glow is its own light.
        osg::ref_ptr<osg::Material> material = new osg::Material;
        material->setColorMode(osg::Material::EMISSION);
        material->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setEmission(osg::Material::FRONT_AND_BACK, osg::Vec4f(1, 1, 1, 1));
        state->setAttributeAndModes(material);

        burn = makeStripImage(burn, 0.5f, sFadeLevels);
        glow = makeStripImage(glow, 0.f, 1);
        for (int glows = 0; glows < 2; ++glows)
        {
            mSolid[glows] = makeLayer(makeState(glows != 0 ? glow : burn, glows != 0, false), glows != 0);
            mNode->addChild(mSolid[glows]);
        }
        for (int glows = 0; glows < 2; ++glows)
        {
            mBlendedState[glows] = makeLayer(makeState(glows != 0 ? glow : burn, glows != 0, true), glows != 0);
            mNode->addChild(mBlendedState[glows]);
        }
    }

    osg::ref_ptr<osg::Geometry> SaberMarks::makeLayer(osg::StateSet* state, bool glow)
    {
        osg::ref_ptr<osg::Geometry> layer = new osg::Geometry;
        layer->setName(glow ? "Jediwind Saber Mark Glow" : "Jediwind Saber Mark Burn");
        layer->setDataVariance(osg::Object::DYNAMIC);
        layer->setUseDisplayList(false);
        layer->setUseVertexBufferObjects(true);
        layer->setVertexArray(new osg::Vec3Array);
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        normals->push_back(osg::Vec3f(0, 0, 1));
        layer->setNormalArray(normals, osg::Array::BIND_OVERALL);
        layer->setTexCoordArray(0, new osg::Vec2Array, osg::Array::BIND_PER_VERTEX);
        layer->setColorArray(new osg::Vec4Array, osg::Array::BIND_PER_VERTEX);
        layer->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, 0));
        layer->setStateSet(state);
        return layer;
    }

    osg::ref_ptr<osg::StateSet> SaberMarks::makeState(osg::ref_ptr<osg::Texture2D> texture, bool glow, bool blended)
    {
        osg::ref_ptr<osg::StateSet> state = new osg::StateSet;
        if (blended)
            state->setRenderBinDetails(sBlendedBin, "DepthSortedBin");
        else
            state->setRenderBinDetails(glow ? sGlowBin : sBurnBin, "RenderBin");
        if (glow)
            // Light added. (The objects shader fades fog out of this blend only, not of GL_ONE GL_ONE.)
            state->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE));
        else
        {
            state->setAttributeAndModes(new osg::BlendFunc(GL_DST_COLOR, GL_SRC_COLOR));
            // What is under the burn has its fog already; more of it would tint the whole strip.
            osg::ref_ptr<osg::Fog> fog = new osg::Fog;
            fog->setMode(osg::Fog::LINEAR);
            fog->setStart(1e7f);
            fog->setEnd(2e7f);
            state->setAttributeAndModes(fog);
        }
        if (texture != nullptr)
            state->setTextureAttributeAndModes(0, texture);
        return state;
    }

    float SaberMarks::random()
    {
        mSeed = mSeed * 1664525u + 1013904223u;
        return static_cast<float>(mSeed >> 8) / static_cast<float>(1u << 24);
    }

    void SaberMarks::cut(Mark& mark, const osg::Vec3f& point, const osg::Vec3f& normal)
    {
        struct Corner
        {
            osg::Vec3f mVertex;
            osg::Vec2f mTexCoord;
            float mTint;
            float mInside;
        };
        std::vector<osg::Vec3f> vertices;
        std::vector<osg::Vec2f> texCoords;
        std::vector<float> tints;
        std::vector<Corner> kept;
        for (std::size_t i = 0; i + 2 < mark.mVertices.size(); i += 3)
        {
            Corner corners[3];
            for (std::size_t c = 0; c < 3; ++c)
                corners[c] = { mark.mVertices[i + c], mark.mTexCoords[i + c], mark.mTints[i + c],
                    (point - mark.mVertices[i + c]) * normal };
            kept.clear();
            for (std::size_t c = 0; c < 3; ++c)
            {
                const Corner& one = corners[c];
                const Corner& next = corners[(c + 1) % 3];
                if (one.mInside >= 0.f)
                    kept.push_back(one);
                if ((one.mInside >= 0.f) != (next.mInside >= 0.f))
                {
                    const float t = one.mInside / (one.mInside - next.mInside);
                    kept.push_back({ one.mVertex + (next.mVertex - one.mVertex) * t,
                        one.mTexCoord + (next.mTexCoord - one.mTexCoord) * t,
                        one.mTint + (next.mTint - one.mTint) * t, 0.f });
                }
            }
            for (std::size_t k = 1; k + 1 < kept.size(); ++k)
                for (const Corner* corner : { &kept[0], &kept[k], &kept[k + 1] })
                {
                    vertices.push_back(corner->mVertex);
                    texCoords.push_back(corner->mTexCoord);
                    tints.push_back(corner->mTint);
                }
        }
        mark.mVertices = std::move(vertices);
        mark.mTexCoords = std::move(texCoords);
        mark.mTints = std::move(tints);
    }

    void SaberMarks::burn(const SurfaceContact& from, const SurfaceContact& to,
        const std::vector<WorldTriangle>& triangles, osg::Node* mover)
    {
        const osg::Vec3f path = to.mPoint - from.mPoint;
        const osg::Vec3f middle = (from.mPoint + to.mPoint) * 0.5f;
        const float depth = getDepth(path.length());

        // The strip seen along the normal at the new end; round a corner, along the old one's too.
        struct View
        {
            osg::Vec3f mAlong;
            osg::Vec3f mAcross;
            osg::Vec3f mNormal;
            float mHalfLength = 0.f;
        };
        std::vector<View> views;
        const auto addView = [&](const osg::Vec3f& normal) {
            View view;
            view.mNormal = normal;
            if (view.mNormal.normalize() == 0.f)
                return;
            view.mAlong = path - view.mNormal * (path * view.mNormal);
            const float length = view.mAlong.normalize();
            if (length < 1e-3f)
                return;
            view.mAcross = view.mAlong ^ view.mNormal;
            view.mHalfLength = length * 0.5f;
            views.push_back(view);
        };
        addView(to.mNormal);
        if (from.mNormal * to.mNormal < sCorner)
            addView(from.mNormal);
        if (views.empty())
            return;

        // The image's scale and the glow's orange vary as Jedi Academy's do, but the scale from
        // stroke to stroke, and the orange gradually along a strip, so that neither shows a seam.
        float imageScale = (0.05f + random() * 0.03f) / sScale;
        const osg::Vec3f colour(
            (215.f + random() * 40.f) / 255.f, (96.f + random() * 32.f) / 255.f, random() * 15.f / 255.f);
        osg::Vec3f firstColour = colour;
        float before = 0.f; // how long the stroke was
        osg::Vec3f direction = path;
        direction.normalize();

        // The strip this one goes on from (in up to four parts), if any: both are cut to the plane
        // halfway between their directions, so they meet along a line.
        std::optional<osg::Vec3f> mitre;
        const std::size_t oldest = mMarks.size() - std::min(mMarks.size(), sJoinSearch);
        for (std::size_t i = mMarks.size(); i-- > oldest;)
        {
            Mark& mark = mMarks[i];
            if (mark.mEnd != from.mPoint)
                continue;
            imageScale = mark.mImageScale;
            firstColour = mark.mGlowColour[1];
            before = mark.mStrokeLength;
            // The cut is square to the surface (to what is halfway between its two sides, in a corner):
            // a step or a fold in it would tilt the cut and take pieces out of the line.
            osg::Vec3f out = from.mNormal + to.mNormal;
            out.normalize();
            osg::Vec3f came = mark.mDirection - out * (mark.mDirection * out);
            osg::Vec3f goes = direction - out * (direction * out);
            if (came.normalize() < 1e-3f || goes.normalize() < 1e-3f)
                continue;
            osg::Vec3f between = came + goes;
            if (between.normalize() < sSharpest)
                continue;
            mitre = between;
            cut(mark, from.mPoint, between);
            mChanged = true;
        }

        std::vector<Mark> parts; // solid or on one see-through thing, still or moving
        std::vector<osg::Vec3f> polygon;
        for (const WorldTriangle& triangle : triangles)
        {
            // Each triangle is burned once, from where it is seen best.
            const View* best = nullptr;
            float facing = sFacing;
            for (const View& view : views)
            {
                float turned = triangle.mNormal * view.mNormal;
                if (triangle.mTwoSided)
                    turned = std::abs(turned);
                if (turned > facing)
                {
                    facing = turned;
                    best = &view;
                }
            }
            if (best == nullptr)
                continue;
            polygon.clear();
            for (const osg::Vec3f& corner : triangle.mCorners)
            {
                const osg::Vec3f off = corner - middle;
                polygon.emplace_back(off * best->mAlong, off * best->mAcross, off * best->mNormal);
            }
            const osg::Vec3f half(best->mHalfLength + sRadius, sRadius, depth);
            for (int axis = 0; axis < 3 && !polygon.empty(); ++axis)
            {
                clip(polygon, axis, 1.f, half[axis]);
                clip(polygon, axis, -1.f, half[axis]);
            }
            if (polygon.size() < 3)
                continue;
            const osg::Vec3f lift
                = (triangle.mNormal * best->mNormal < 0.f ? -triangle.mNormal : triangle.mNormal) * sLift;
            const bool moving = triangle.mMoving && mover != nullptr;
            auto found = std::find_if(parts.begin(), parts.end(), [&](const Mark& mark) {
                return mark.mBlended == triangle.mBlended && mark.mMoving == moving
                    && (!mark.mBlended || mark.mSortCentre == triangle.mSortCentre);
            });
            if (found == parts.end())
            {
                found = parts.emplace(parts.end());
                found->mBlended = triangle.mBlended;
                found->mMoving = moving;
                found->mSortCentre = triangle.mSortCentre;
            }
            Mark& part = *found;
            for (std::size_t i = 1; i + 1 < polygon.size(); ++i)
                for (const osg::Vec3f* corner : { &polygon[0], &polygon[i], &polygon[i + 1] })
                {
                    part.mVertices.push_back(middle + best->mAlong * corner->x() + best->mAcross * corner->y()
                        + best->mNormal * corner->z() + lift);
                    part.mTexCoords.emplace_back(
                        (before + best->mHalfLength + corner->x()) * imageScale, 0.5f + corner->y() / (2.f * sRadius));
                    part.mTints.push_back(
                        std::clamp(0.5f + corner->x() / (2.f * best->mHalfLength), 0.f, 1.f));
                }
        }

        for (Mark& part : parts)
        {
            if (mitre)
                cut(part, from.mPoint, -*mitre);
            if (part.mVertices.empty())
                continue;
            part.mGlowColour[0] = firstColour;
            part.mGlowColour[1] = colour;
            part.mEnd = to.mPoint;
            part.mDirection = direction;
            part.mStrokeLength = before + path.length();
            part.mImageScale = imageScale;
            if (part.mMoving)
            {
                part.mMover = mover;
                part.mMoverPlace = placeOf(*mover);
            }
            if (mMarks.size() >= mCapacity)
                mMarks.pop_front();
            mMarks.push_back(std::move(part));
            mChanged = true;
        }
    }

    float SaberMarks::getGlow(std::size_t index) const
    {
        const float left = mTiming.mGlow - mMarks.at(index).mAge;
        if (mTiming.mGlowFade <= 0.f)
            return left > 0.f ? 1.f : 0.f;
        return std::clamp(left / mTiming.mGlowFade, 0.f, 1.f);
    }

    float SaberMarks::getOpacity(std::size_t index) const
    {
        const float left = mTiming.mLife - mMarks.at(index).mAge;
        if (mTiming.mFade <= 0.f)
            return left > 0.f ? 1.f : 0.f;
        return std::clamp(left / mTiming.mFade, 0.f, 1.f);
    }

    int SaberMarks::getFadeLevel(std::size_t index) const
    {
        return std::clamp(static_cast<int>((1.f - getOpacity(index)) * sFadeLevels), 0, sFadeLevels - 1);
    }

    void SaberMarks::update(float dt)
    {
        bool burns = std::exchange(mChanged, false);
        bool glows = burns;
        for (std::size_t i = 0; i < mMarks.size(); ++i)
        {
            Mark& mark = mMarks[i];
            const int level = getFadeLevel(i);
            glows = glows || getGlow(i) > 0.f;
            mark.mAge += dt;
            burns = burns || getFadeLevel(i) != level;
            if (!mark.mMoving || mark.mVertices.empty())
                continue;
            osg::ref_ptr<osg::Node> mover;
            if (!mark.mMover.lock(mover))
            {
                // What it was on is gone; the empty mark runs out in its turn.
                mark.mVertices.clear();
                mark.mTexCoords.clear();
                mark.mTints.clear();
                burns = glows = true;
                continue;
            }
            const osg::Matrixd place = placeOf(*mover);
            if (sameMatrix(place, mark.mMoverPlace))
                continue;
            const osg::Matrixd moved = osg::Matrixd::inverse(mark.mMoverPlace) * place;
            for (osg::Vec3f& vertex : mark.mVertices)
                vertex = osg::Vec3f(osg::Vec3d(vertex) * moved);
            mark.mSortCentre = osg::Vec3f(osg::Vec3d(mark.mSortCentre) * moved);
            mark.mMoverPlace = place;
            burns = glows = true;
        }
        while (!mMarks.empty() && mMarks.front().mAge >= mTiming.mLife)
        {
            mMarks.pop_front();
            burns = true;
        }

        if (!burns && !glows)
            return;
        if (!mMarks.empty() && !mMarks.back().mVertices.empty()
            && (mMarks.back().mVertices.front() - mAnchor).length() > sAnchorReach)
        {
            mAnchor = mMarks.back().mVertices.front();
            mNode->setMatrix(osg::Matrixd::translate(osg::Vec3d(mAnchor)));
            burns = glows = true;
        }
        if (burns)
            rebuild(false);
        if (glows)
            rebuild(true);
    }

    void SaberMarks::rebuild(bool glow)
    {
        const int kind = glow ? 1 : 0;
        fill(*mSolid[kind], glow, nullptr);

        const auto wanted = [&](const osg::Vec3f& centre) {
            return std::any_of(mMarks.begin(), mMarks.end(),
                [&](const Mark& mark) { return mark.mBlended && mark.mSortCentre == centre; });
        };
        std::erase_if(mBlended, [&](const BlendedLayers& layers) {
            if (wanted(layers.mSortCentre))
                return false;
            for (const osg::ref_ptr<osg::Geometry>& layer : layers.mLayers)
                mNode->removeChild(layer);
            return true;
        });
        for (const Mark& mark : mMarks)
        {
            if (!mark.mBlended || std::any_of(mBlended.begin(), mBlended.end(), [&](const BlendedLayers& layers) {
                    return layers.mSortCentre == mark.mSortCentre;
                }))
                continue;
            BlendedLayers layers;
            layers.mSortCentre = mark.mSortCentre;
            for (int k = 0; k < 2; ++k)
            {
                layers.mLayers[k] = makeLayer(mBlendedState[k]->getStateSet(), k != 0);
                layers.mLayers[k]->setCullCallback(new SortAfter(k != 0 ? 0.1f : 0.05f));
                mNode->addChild(layers.mLayers[k]);
            }
            mBlended.push_back(std::move(layers));
        }
        for (const BlendedLayers& layers : mBlended)
        {
            fill(*layers.mLayers[kind], glow, &layers.mSortCentre);
            for (const osg::ref_ptr<osg::Geometry>& layer : layers.mLayers)
                dynamic_cast<SortAfter&>(*layer->getCullCallback()).mCentre = layers.mSortCentre - mAnchor;
        }
    }

    void SaberMarks::fill(osg::Geometry& layer, bool glow, const osg::Vec3f* sortCentre)
    {
        auto* vertices = static_cast<osg::Vec3Array*>(layer.getVertexArray());
        auto* texCoords = static_cast<osg::Vec2Array*>(layer.getTexCoordArray(0));
        auto* colors = static_cast<osg::Vec4Array*>(layer.getColorArray());
        vertices->clear();
        texCoords->clear();
        colors->clear();
        for (std::size_t i = 0; i < mMarks.size(); ++i)
        {
            const Mark& mark = mMarks[i];
            if (mark.mBlended != (sortCentre != nullptr) || (mark.mBlended && mark.mSortCentre != *sortCentre))
                continue;
            const float strength = getGlow(i);
            if (glow && strength <= 0.f)
                continue;
            const float level = static_cast<float>(getFadeLevel(i));
            for (std::size_t k = 0; k < mark.mVertices.size(); ++k)
            {
                vertices->push_back(mark.mVertices[k] - mAnchor);
                osg::Vec2f uv = mark.mTexCoords[k];
                if (!glow)
                    uv.y() = (level + std::clamp(uv.y(), 0.f, 1.f)) / static_cast<float>(sFadeLevels);
                texCoords->push_back(uv);
                const osg::Vec3f tint
                    = mark.mGlowColour[0] + (mark.mGlowColour[1] - mark.mGlowColour[0]) * mark.mTints[k];
                colors->push_back(glow ? osg::Vec4f(tint * strength, 1.f) : osg::Vec4f(1.f, 1.f, 1.f, 1.f));
            }
        }
        static_cast<osg::DrawArrays*>(layer.getPrimitiveSet(0))->setCount(static_cast<GLsizei>(vertices->size()));
        vertices->dirty();
        texCoords->dirty();
        colors->dirty();
        layer.dirtyBound();
    }
}
