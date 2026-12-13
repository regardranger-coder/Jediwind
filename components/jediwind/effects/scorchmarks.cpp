#include "scorchmarks.hpp"
#include "sortafter.hpp"

#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/Material>
#include <osg/Math>
#include <osg/PolygonOffset>

#include <algorithm>
#include <cmath>

namespace Jediwind::Effects
{
    namespace
    {
        /// Off the surface, against rounding; the polygon offset does the rest.
        constexpr float sLift = 0.08f;
        /// Triangles turned further from the mark than this would smear it.
        constexpr float sFacing = 0.35f;
        /// How far before and behind the surface the mark reaches, as a part of its half width.
        constexpr float sDepth = 0.6f;
        constexpr int sFadeLevels = 16;
        /// Solid things are drawn in bin 0, a saber's burns in 7, water in 9, see-through things in 10.
        constexpr int sMarkBin = 6;
        constexpr int sBlendedBin = 10;
        constexpr float sAnchorReach = 4096.f;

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

        osg::Matrixd placeOf(const osg::Node& node)
        {
            const osg::NodePathList paths = node.getParentalNodePaths();
            return paths.empty() ? osg::Matrixd::identity() : osg::computeLocalToWorld(paths.front());
        }
    }

    ScorchMarks::ScorchMarks(
        std::size_t capacity, float life, float fade, std::function<void(osg::Node&)> prepare)
        : mNode(new osg::MatrixTransform)
        , mCapacity(std::max<std::size_t>(capacity, 1))
        , mLife(life)
        , mFade(fade)
        , mPrepare(std::move(prepare))
    {
        osg::StateSet* state = mNode->getOrCreateStateSet();
        // AutoDepth follows the renderer's reversed-Z setting; a plain osg::Depth would fail every test there.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        const float nearer = SceneUtil::AutoDepth::isReversed() ? 1.f : -1.f;
        state->setAttributeAndModes(new osg::PolygonOffset(nearer, nearer * 2.f));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
    }

    osg::ref_ptr<osg::Geometry> ScorchMarks::makeLayer(
        osg::ref_ptr<osg::Texture2D> texture, bool covers, bool blended)
    {
        osg::ref_ptr<osg::Geometry> layer = new osg::Geometry;
        layer->setName("Jediwind Scorch Mark");
        layer->setDataVariance(osg::Object::DYNAMIC);
        layer->setUseDisplayList(false);
        layer->setUseVertexBufferObjects(true);
        layer->setVertexArray(new osg::Vec3Array);
        layer->setNormalArray(new osg::Vec3Array, osg::Array::BIND_PER_VERTEX);
        layer->setTexCoordArray(0, new osg::Vec2Array, osg::Array::BIND_PER_VERTEX);
        layer->setColorArray(new osg::Vec4Array, osg::Array::BIND_PER_VERTEX);
        layer->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, 0));

        osg::StateSet* state = layer->getOrCreateStateSet();
        state->setTextureAttributeAndModes(0, texture);
        // Soot is lit like the wall it is on; what glows has its own light.
        osg::ref_ptr<osg::Material> material = new osg::Material;
        material->setColorMode(covers ? osg::Material::AMBIENT_AND_DIFFUSE : osg::Material::EMISSION);
        material->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        state->setAttributeAndModes(material);
        state->setAttributeAndModes(
            covers ? new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA) : new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE));
        if (blended)
            state->setRenderBinDetails(sBlendedBin, "DepthSortedBin");
        else
            state->setRenderBinDetails(sMarkBin, "RenderBin");
        if (mPrepare)
            mPrepare(*layer);
        return layer;
    }

    bool ScorchMarks::add(const Primitive& decal, const SurfaceContact& contact,
        const std::vector<WorldTriangle>& triangles, osg::Node* mover, const EffectTextureLoader& loadTexture,
        const EffectShaderFinder& findShader, float unitScale)
    {
        if (decal.mShaders.empty())
            return false;
        osg::Vec3f normal = contact.mNormal;
        const float half = decal.mSize.mStart.pick(random()) * unitScale;
        if (normal.normalize() == 0.f || half <= 0.f)
            return false;

        const osg::Vec3f helper = std::abs(normal.z()) < 0.9f ? osg::Vec3f(0, 0, 1) : osg::Vec3f(1, 0, 0);
        osg::Vec3f first = helper ^ normal;
        first.normalize();
        const osg::Vec3f second = normal ^ first;
        const float turn = osg::DegreesToRadians(decal.mRotation.pick(random()));
        const osg::Vec3f across = first * std::cos(turn) + second * std::sin(turn);
        const osg::Vec3f up = second * std::cos(turn) - first * std::sin(turn);

        Mark mark;
        mark.mNormal = normal;
        bool blended = false;
        std::vector<osg::Vec3f> polygon;
        for (const WorldTriangle& triangle : triangles)
        {
            const float facing = triangle.mNormal * normal;
            if ((triangle.mTwoSided ? std::abs(facing) : facing) < sFacing)
                continue;
            polygon.clear();
            for (const osg::Vec3f& corner : triangle.mCorners)
            {
                const osg::Vec3f from = corner - contact.mPoint;
                polygon.emplace_back(from * across, from * up, from * normal);
            }
            for (int axis = 0; axis < 3 && polygon.size() >= 3; ++axis)
                for (const float side : { 1.f, -1.f })
                    clip(polygon, axis, side, axis == 2 ? half * sDepth : half);
            if (polygon.size() < 3)
                continue;
            for (std::size_t i = 1; i + 1 < polygon.size(); ++i)
                for (const osg::Vec3f& at : { polygon[0], polygon[i], polygon[i + 1] })
                {
                    mark.mVertices.push_back(
                        contact.mPoint + across * at.x() + up * at.y() + normal * (at.z() + sLift));
                    mark.mTexCoords.emplace_back(0.5f + at.x() / (2.f * half), 0.5f + at.y() / (2.f * half));
                }
            if (triangle.mBlended && !blended)
            {
                blended = true;
                mark.mSortCentre = triangle.mSortCentre;
            }
            mark.mMoves = mark.mMoves || triangle.mMoving;
        }
        if (mark.mVertices.empty())
            return false;

        const std::size_t pick = std::min(
            decal.mShaders.size() - 1, static_cast<std::size_t>(random() * static_cast<float>(decal.mShaders.size())));
        mark.mLayer = decal.mShaders[pick];
        EffectShader shader;
        shader.mImages = { mark.mLayer };
        if (findShader)
            shader = findShader(mark.mLayer);
        mark.mCovers = decal.mUseAlpha || shader.mBlend == ShaderBlend::Cover;
        const auto known = mLayers.find(mark.mLayer);
        if (known == mLayers.end() || blended)
        {
            osg::ref_ptr<osg::Texture2D> texture
                = shader.mImages.empty() ? nullptr : loadTexture(shader.mImages.front());
            if (texture == nullptr)
                return false;
            osg::ref_ptr<osg::Geometry> layer = makeLayer(texture, mark.mCovers, blended);
            mNode->addChild(layer);
            if (blended)
            {
                layer->setCullCallback(new SortAfter(1.f));
                mark.mOwn = layer;
            }
            else
                mLayers.emplace(mark.mLayer, layer);
        }
        const float u = random();
        mark.mRgb = decal.mRgb.mStart.pick(osg::Vec3f(u, u, u));
        mark.mAlpha = std::clamp(decal.mAlpha.mStart.pick(random()), 0.f, 1.f);
        if (mark.mMoves && mover != nullptr)
        {
            mark.mMover = mover;
            mark.mMoverPlace = placeOf(*mover);
        }
        while (mMarks.size() >= mCapacity)
            remove(0);
        mMarks.push_back(std::move(mark));
        rebuild();
        return true;
    }

    void ScorchMarks::remove(std::size_t index)
    {
        if (mMarks[index].mOwn != nullptr)
            mNode->removeChild(mMarks[index].mOwn);
        mMarks.erase(mMarks.begin() + static_cast<std::ptrdiff_t>(index));
    }

    void ScorchMarks::clear()
    {
        while (!mMarks.empty())
            remove(mMarks.size() - 1);
        rebuild();
    }

    float ScorchMarks::getOpacity(const Mark& mark) const
    {
        return std::clamp((mLife - mark.mAge) / mFade, 0.f, 1.f);
    }

    float ScorchMarks::getOpacity(std::size_t index) const
    {
        return getOpacity(mMarks.at(index));
    }

    int ScorchMarks::getFadeLevel(const Mark& mark) const
    {
        return static_cast<int>(std::ceil(getOpacity(mark) * sFadeLevels));
    }

    void ScorchMarks::update(float dt)
    {
        bool changed = false;
        for (std::size_t i = 0; i < mMarks.size();)
        {
            Mark& mark = mMarks[i];
            const int level = getFadeLevel(mark);
            mark.mAge += dt;
            osg::ref_ptr<osg::Node> mover;
            // What it was on is gone, and it with that.
            const bool lost = mark.mMoves && (!mark.mMover.lock(mover) || mover->getNumParents() == 0);
            if (mark.mAge >= mLife || lost)
            {
                remove(i);
                changed = true;
                continue;
            }
            if (mark.mMoves)
            {
                const osg::Matrixd place = placeOf(*mover);
                if (place != mark.mMoverPlace)
                {
                    const osg::Matrixd step = osg::Matrixd::inverse(mark.mMoverPlace) * place;
                    for (osg::Vec3f& vertex : mark.mVertices)
                        vertex = osg::Vec3f(osg::Vec3d(vertex) * step);
                    mark.mNormal = osg::Vec3f(osg::Matrixd::transform3x3(osg::Vec3d(mark.mNormal), step));
                    mark.mNormal.normalize();
                    mark.mSortCentre = osg::Vec3f(osg::Vec3d(mark.mSortCentre) * step);
                    mark.mMoverPlace = place;
                    changed = true;
                }
            }
            changed = changed || getFadeLevel(mark) != level;
            ++i;
        }
        if (changed)
            rebuild();
    }

    void ScorchMarks::rebuild()
    {
        if (!mMarks.empty() && (mMarks.back().mVertices.front() - mAnchor).length() > sAnchorReach)
        {
            mAnchor = mMarks.back().mVertices.front();
            mNode->setMatrix(osg::Matrixd::translate(mAnchor));
        }
        const auto edit = [](osg::Geometry& layer, const auto& fill) {
            auto& vertices = static_cast<osg::Vec3Array&>(*layer.getVertexArray());
            auto& normals = static_cast<osg::Vec3Array&>(*layer.getNormalArray());
            auto& texCoords = static_cast<osg::Vec2Array&>(*layer.getTexCoordArray(0));
            auto& colors = static_cast<osg::Vec4Array&>(*layer.getColorArray());
            vertices.clear();
            normals.clear();
            texCoords.clear();
            colors.clear();
            fill(vertices, normals, texCoords, colors);
            static_cast<osg::DrawArrays*>(layer.getPrimitiveSet(0))->setCount(static_cast<GLsizei>(vertices.size()));
            vertices.dirty();
            normals.dirty();
            texCoords.dirty();
            colors.dirty();
            layer.dirtyBound();
        };
        const auto put = [this](const Mark& mark, osg::Vec3Array& vertices, osg::Vec3Array& normals,
                             osg::Vec2Array& texCoords, osg::Vec4Array& colors) {
            const float alpha = mark.mAlpha * static_cast<float>(getFadeLevel(mark)) / sFadeLevels;
            const osg::Vec4f color = mark.mCovers ? osg::Vec4f(mark.mRgb, alpha) : osg::Vec4f(mark.mRgb * alpha, 1.f);
            for (std::size_t i = 0; i < mark.mVertices.size(); ++i)
            {
                vertices.push_back(mark.mVertices[i] - mAnchor);
                normals.push_back(mark.mNormal);
                texCoords.push_back(mark.mTexCoords[i]);
                colors.push_back(color);
            }
        };
        for (const auto& [name, layer] : mLayers)
            edit(*layer, [&](auto&... arrays) {
                for (const Mark& mark : mMarks)
                    if (mark.mOwn == nullptr && mark.mLayer == name)
                        put(mark, arrays...);
            });
        for (const Mark& mark : mMarks)
            if (mark.mOwn != nullptr)
            {
                edit(*mark.mOwn, [&](auto&... arrays) { put(mark, arrays...); });
                dynamic_cast<SortAfter&>(*mark.mOwn->getCullCallback()).mCentre = mark.mSortCentre - mAnchor;
            }
    }
}
