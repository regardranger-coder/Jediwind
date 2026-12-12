#include "propmodel.hpp"

#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>

#include <osg/Geometry>
#include <osg/Group>
#include <osg/Material>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <stdexcept>

namespace Jediwind::Props
{
    namespace
    {
        constexpr std::string_view sModelDirectory = "meshes/jediwind/props/";

        /// Triangles with flat normals, gathered part by part.
        class Mesh
        {
        public:
            void triangle(const osg::Vec3f& a, const osg::Vec3f& b, const osg::Vec3f& c)
            {
                osg::Vec3f normal = (b - a) ^ (c - a);
                if (normal.normalize() < 1e-9f)
                    return;
                for (const osg::Vec3f& v : { a, b, c })
                {
                    mVertices->push_back(v);
                    mNormals->push_back(normal);
                }
            }

            void quad(const osg::Vec3f& a, const osg::Vec3f& b, const osg::Vec3f& c, const osg::Vec3f& d)
            {
                triangle(a, b, c);
                triangle(a, c, d);
            }

            /// A box about `centre` with half-axes `x`, `y` and `z` (a right-handed frame).
            void box(const osg::Vec3f& centre, const osg::Vec3f& x, const osg::Vec3f& y, const osg::Vec3f& z)
            {
                const auto corner = [&](float sx, float sy, float sz) { return centre + x * sx + y * sy + z * sz; };
                quad(corner(1, -1, -1), corner(1, 1, -1), corner(1, 1, 1), corner(1, -1, 1));
                quad(corner(-1, 1, -1), corner(-1, -1, -1), corner(-1, -1, 1), corner(-1, 1, 1));
                quad(corner(1, 1, -1), corner(-1, 1, -1), corner(-1, 1, 1), corner(1, 1, 1));
                quad(corner(-1, -1, -1), corner(1, -1, -1), corner(1, -1, 1), corner(-1, -1, 1));
                quad(corner(-1, -1, 1), corner(1, -1, 1), corner(1, 1, 1), corner(-1, 1, 1));
                quad(corner(-1, 1, -1), corner(1, 1, -1), corner(1, -1, -1), corner(-1, -1, -1));
            }

            /// A square bar of half-thickness `half` from `from` to `to`.
            void bar(const osg::Vec3f& from, const osg::Vec3f& to, float half)
            {
                osg::Vec3f along = to - from;
                const float length = along.normalize();
                if (length < 1e-6f)
                    return;
                osg::Vec3f side = along ^ (std::abs(along.z()) < 0.9f ? osg::Vec3f(0, 0, 1) : osg::Vec3f(1, 0, 0));
                side.normalize();
                const osg::Vec3f up = side ^ along;
                box((from + to) * 0.5f, along * (length * 0.5f + half), side * half, up * half);
            }

            osg::ref_ptr<osg::Geometry> finish(std::string_view name, osg::Material* material) const
            {
                osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
                geometry->setName(std::string(name));
                geometry->setVertexArray(mVertices);
                geometry->setNormalArray(mNormals, osg::Array::BIND_PER_VERTEX);
                geometry->addPrimitiveSet(
                    new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(mVertices->size())));
                geometry->getOrCreateStateSet()->setAttributeAndModes(material);
                return geometry;
            }

            bool empty() const { return mVertices->empty(); }

        private:
            osg::ref_ptr<osg::Vec3Array> mVertices = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec3Array> mNormals = new osg::Vec3Array;
        };

        /// Dark metal, lit by the scene.
        osg::ref_ptr<osg::Material> metal(const osg::Vec3f& tint)
        {
            osg::ref_ptr<osg::Material> material = new osg::Material;
            material->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(tint, 1.f));
            material->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(tint, 1.f));
            material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0.f, 0.f, 0.f, 1.f));
            material->setEmission(osg::Material::FRONT_AND_BACK, osg::Vec4f(tint * 0.12f, 1.f));
            return material;
        }

        /// A body that gives light of its own: `glow` of its colour is emitted,
        /// the rest is lit, so its facets still show.
        osg::ref_ptr<osg::Material> lightBody(const osg::Vec4f& color, float glow)
        {
            const osg::Vec3f rgb(color.r(), color.g(), color.b());
            osg::ref_ptr<osg::Material> material = new osg::Material;
            material->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(rgb * (1.f - glow), 1.f));
            material->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(rgb * (1.f - glow), 1.f));
            material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0.f, 0.f, 0.f, 1.f));
            material->setEmission(osg::Material::FRONT_AND_BACK, osg::Vec4f(rgb * glow, 1.f));
            return material;
        }

        void buildCube(Mesh& body, Mesh& frame)
        {
            constexpr float half = 4.5f;
            const osg::Vec3f centre(0.f, 0.f, half);
            body.box(centre, osg::Vec3f(half - 0.35f, 0, 0), osg::Vec3f(0, half - 0.35f, 0), osg::Vec3f(0, 0, half - 0.35f));
            // The twelve edges.
            for (int axis = 0; axis < 3; ++axis)
                for (float a : { -1.f, 1.f })
                    for (float b : { -1.f, 1.f })
                    {
                        osg::Vec3f from, to;
                        from[axis] = -half;
                        to[axis] = half;
                        from[(axis + 1) % 3] = to[(axis + 1) % 3] = a * half;
                        from[(axis + 2) % 3] = to[(axis + 2) % 3] = b * half;
                        frame.bar(centre + from, centre + to, 0.42f);
                    }
            // A diamond on each face, corner to the middle of each edge.
            for (int axis = 0; axis < 3; ++axis)
                for (float side : { -1.f, 1.f })
                {
                    osg::Vec3f normal, u, v;
                    normal[axis] = side * (half + 0.05f);
                    u[(axis + 1) % 3] = half * 0.72f;
                    v[(axis + 2) % 3] = half * 0.72f;
                    const std::array<osg::Vec3f, 4> points{ u, v, -u, -v };
                    for (std::size_t i = 0; i < points.size(); ++i)
                        frame.bar(centre + normal + points[i], centre + normal + points[(i + 1) % 4], 0.22f);
                }
        }

        void buildPyramid(Mesh& body, Mesh& frame)
        {
            constexpr float half = 5.f;
            constexpr float height = 10.5f;
            const osg::Vec3f apex(0.f, 0.f, height);
            const std::array<osg::Vec3f, 4> base{ osg::Vec3f(half, half, 0), osg::Vec3f(-half, half, 0),
                osg::Vec3f(-half, -half, 0), osg::Vec3f(half, -half, 0) };
            // The body sits a little inside the frame.
            const auto inside = [&](const osg::Vec3f& p) {
                return osg::Vec3f(p.x() * 0.9f, p.y() * 0.9f, p.z() * 0.93f + 0.3f);
            };
            for (std::size_t i = 0; i < base.size(); ++i)
                body.triangle(inside(base[i]), inside(base[(i + 1) % 4]), inside(apex));
            body.quad(inside(base[3]), inside(base[2]), inside(base[1]), inside(base[0]));
            for (std::size_t i = 0; i < base.size(); ++i)
            {
                frame.bar(base[i], base[(i + 1) % 4], 0.42f);
                frame.bar(base[i], apex, 0.36f);
                // Two bands round it, a third and two thirds of the way up.
                for (float t : { 0.36f, 0.68f })
                    frame.bar(base[i] + (apex - base[i]) * t, base[(i + 1) % 4] + (apex - base[(i + 1) % 4]) * t, 0.2f);
            }
        }

        void buildCrystal(Mesh& body)
        {
            // Lying along Y: a six-sided shaft, a long point one way and a blunt one the other.
            constexpr float radius = 1.5f;
            constexpr int sides = 6;
            const osg::Vec3f centre(0.f, 0.f, radius * 0.87f);
            const osg::Vec3f tip = centre + osg::Vec3f(0, 4.6f, 0);
            const osg::Vec3f butt = centre + osg::Vec3f(0, -3.4f, 0);
            std::array<osg::Vec3f, sides> front, back;
            for (int i = 0; i < sides; ++i)
            {
                const float angle = 2.f * 3.14159265f * static_cast<float>(i) / sides;
                const osg::Vec3f ring(std::cos(angle) * radius, 0.f, std::sin(angle) * radius);
                front[i] = centre + ring + osg::Vec3f(0, 2.2f, 0);
                back[i] = centre + ring * 0.85f + osg::Vec3f(0, -2.6f, 0);
            }
            for (int i = 0; i < sides; ++i)
            {
                const int next = (i + 1) % sides;
                body.quad(back[i], front[i], front[next], back[next]);
                body.triangle(front[i], tip, front[next]);
                body.triangle(back[next], butt, back[i]);
            }
        }

        void buildLens(Mesh& body, Mesh& frame)
        {
            constexpr float outer = 3.2f;
            constexpr float inner = 2.3f;
            constexpr float height = 1.5f;
            constexpr int sides = 16;
            for (int i = 0; i < sides; ++i)
            {
                const float a0 = 2.f * 3.14159265f * static_cast<float>(i) / sides;
                const float a1 = 2.f * 3.14159265f * static_cast<float>(i + 1) / sides;
                const osg::Vec3f d0(std::cos(a0), std::sin(a0), 0.f), d1(std::cos(a1), std::sin(a1), 0.f);
                const osg::Vec3f top(0, 0, height);
                frame.quad(d0 * outer, d1 * outer, d1 * outer + top, d0 * outer + top); // the rim
                frame.quad(d0 * outer + top, d1 * outer + top, d1 * inner + top, d0 * inner + top); // its top
                frame.quad(d1 * outer, d0 * outer, d0 * inner, d1 * inner); // and underside
                frame.quad(d1 * inner, d0 * inner, d0 * inner + top, d1 * inner + top); // the inside of the ring
                // The disc of light, a little below the rim's top and above its underside.
                const osg::Vec3f upper(0, 0, height * 0.72f), lower(0, 0, height * 0.28f);
                body.triangle(upper, d0 * inner + upper, d1 * inner + upper);
                body.triangle(lower, d1 * inner + lower, d0 * inner + lower);
            }
        }

        bool isHex(std::string_view text)
        {
            return text.size() == 6
                && std::all_of(text.begin(), text.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
        }
    }

    namespace
    {
        void buildPowerCell(Mesh& body, Mesh& frame)
        {
            // A flat case lying on the ground, a strip of light along its top and a contact at one end.
            frame.box(osg::Vec3f(0.f, 0.f, 1.3f), osg::Vec3f(2.2f, 0, 0), osg::Vec3f(0, 4.2f, 0), osg::Vec3f(0, 0, 1.3f));
            frame.box(osg::Vec3f(0.f, 4.6f, 1.3f), osg::Vec3f(1.2f, 0, 0), osg::Vec3f(0, 0.5f, 0), osg::Vec3f(0, 0, 0.7f));
            body.box(osg::Vec3f(0.f, -0.3f, 2.65f), osg::Vec3f(1.1f, 0, 0), osg::Vec3f(0, 3.f, 0), osg::Vec3f(0, 0, 0.12f));
        }
    }

    std::string_view propKindName(PropKind kind)
    {
        switch (kind)
        {
            case PropKind::HolocronCube:
                return "holocron_cube";
            case PropKind::HolocronPyramid:
                return "holocron_pyramid";
            case PropKind::Lens:
                return "lens";
            case PropKind::PowerCell:
                return "cell";
            case PropKind::Crystal:
                break;
        }
        return "crystal";
    }

    std::optional<PropKind> propKindFromName(std::string_view name)
    {
        for (PropKind kind : { PropKind::HolocronCube, PropKind::HolocronPyramid, PropKind::Crystal, PropKind::Lens,
                 PropKind::PowerCell })
            if (Misc::StringUtils::ciEqual(name, propKindName(kind)))
                return kind;
        return std::nullopt;
    }

    osg::Vec4f defaultPropColor(PropKind kind)
    {
        switch (kind)
        {
            case PropKind::HolocronCube:
                return { 0.35f, 0.7f, 1.f, 1.f };
            case PropKind::HolocronPyramid:
                return { 1.f, 0.14f, 0.1f, 1.f };
            case PropKind::Lens:
                return { 0.75f, 0.85f, 0.95f, 1.f };
            case PropKind::PowerCell:
                return { 1.f, 0.25f, 0.1f, 1.f };
            case PropKind::Crystal:
                break;
        }
        return { 0.82f, 0.88f, 0.94f, 1.f };
    }

    bool isPropModel(std::string_view model)
    {
        return Misc::StringUtils::ciEndsWith(model, "." + std::string(sPropModelExtension))
            && model.size() > sPropModelExtension.size() + 1;
    }

    std::optional<PropModelName> parsePropModelPath(std::string_view normalizedPath)
    {
        if (!Misc::StringUtils::ciStartsWith(normalizedPath, sModelDirectory))
            return std::nullopt;
        std::string_view name = normalizedPath.substr(sModelDirectory.size());
        const std::string suffix = "." + std::string(sPropModelExtension);
        if (!Misc::StringUtils::ciEndsWith(name, suffix) || name.find('/') != std::string_view::npos)
            return std::nullopt;
        name.remove_suffix(suffix.size());
        const std::size_t dot = name.find('.');
        const std::optional<PropKind> kind = propKindFromName(name.substr(0, dot));
        if (!kind)
            return std::nullopt;
        PropModelName result;
        result.mKind = *kind;
        result.mColor = defaultPropColor(*kind);
        if (dot != std::string_view::npos)
        {
            const std::string_view colour = name.substr(dot + 1);
            if (!isHex(colour))
                return std::nullopt;
            const unsigned long rgb = std::stoul(std::string(colour), nullptr, 16);
            result.mColor
                = { ((rgb >> 16) & 0xff) / 255.f, ((rgb >> 8) & 0xff) / 255.f, (rgb & 0xff) / 255.f, 1.f };
        }
        return result;
    }

    osg::ref_ptr<osg::Node> buildPropModel(const PropModelName& name)
    {
        Mesh body, frame;
        osg::Vec3f frameTint(0.34f, 0.3f, 0.22f); // old bronze
        float glow = 0.85f;
        switch (name.mKind)
        {
            case PropKind::HolocronCube:
                buildCube(body, frame);
                break;
            case PropKind::HolocronPyramid:
                buildPyramid(body, frame);
                frameTint = osg::Vec3f(0.16f, 0.15f, 0.17f); // black iron
                break;
            case PropKind::Crystal:
                buildCrystal(body);
                glow = 0.6f; // its facets catch the light
                break;
            case PropKind::Lens:
                buildLens(body, frame);
                frameTint = osg::Vec3f(0.42f, 0.44f, 0.48f); // steel
                break;
            case PropKind::PowerCell:
                buildPowerCell(body, frame);
                frameTint = osg::Vec3f(0.2f, 0.21f, 0.23f); // gunmetal
                break;
        }
        osg::ref_ptr<osg::Group> group = new osg::Group;
        group->setName("Jediwind Prop");
        group->addChild(body.finish("Jediwind Prop Body", lightBody(name.mColor, glow)));
        if (!frame.empty())
            group->addChild(frame.finish("Jediwind Prop Frame", metal(frameTint)));
        return group;
    }

    osg::ref_ptr<osg::Node> loadPropModel(std::string_view normalizedPath)
    {
        const std::optional<PropModelName> name = parsePropModelPath(normalizedPath);
        if (!name)
            throw std::runtime_error("not a prop model path: " + std::string(normalizedPath));
        osg::ref_ptr<osg::Node> model = buildPropModel(*name);
        model->setName(std::string(normalizedPath));
        return model;
    }
}
