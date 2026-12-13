#include "blastermodel.hpp"

#include "saberloader.hpp"
#include "sabermodel.hpp"

#include <components/jediwind/ghoul2/glmfile.hpp>
#include <components/jediwind/ghoul2/glmscene.hpp>
#include <components/jediwind/weapons/viewweapon.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>
#include <components/debug/debuglog.hpp>

#include <osg/ComputeBoundsVisitor>
#include <osg/Geometry>
#include <osg/MatrixTransform>
#include <osg/NodeVisitor>
#include <osg/TriangleFunctor>
#include <osg/io_utils>
#include <osg/Texture2D>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace Jediwind::Saber
{
    namespace
    {
        constexpr std::string_view sModelDirectory = "meshes/jediwind/blasters/";
        constexpr std::string_view sBoltName = "bolt";
        constexpr std::string_view sViewPart = "view";
        constexpr std::array<std::pair<std::string_view, GunMeshHold>, 3> sHolds{ {
            { "crossbow", GunMeshHold::Crossbow },
            { "bow", GunMeshHold::Bow },
            { "flipped", GunMeshHold::Flipped },
        } };

        /// A bolt's length and thickness against a saber blade's, Jedi Academy units.
        constexpr float sBoltLength = 26.f;
        constexpr float sBoltThickness = 0.55f;

        BlasterModelKind kindOf(Weapons::Gun gun)
        {
            return Weapons::gunSpec(gun).mGrip == Weapons::GunGrip::Pistol ? BlasterModelKind::Pistol
                                                                           : BlasterModelKind::Rifle;
        }

        std::optional<int> parsePercent(std::string_view text)
        {
            int value = 0;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
            if (error != std::errc() || end != text.data() + text.size() || value < 1 || value > 2000)
                return std::nullopt;
            return value;
        }

        int toPercent(float scale)
        {
            return std::clamp(static_cast<int>(std::lround(scale * 100.f)), 1, 2000);
        }
    }

    std::string_view blasterModelKindName(BlasterModelKind kind)
    {
        switch (kind)
        {
            case BlasterModelKind::Rifle:
                return "rifle";
            case BlasterModelKind::Bolt:
                return sBoltName;
            case BlasterModelKind::Pistol:
                break;
        }
        return "pistol";
    }

    std::optional<BlasterModelKind> blasterModelKindFromName(std::string_view name)
    {
        if (Misc::StringUtils::ciEqual(name, sBoltName))
            return BlasterModelKind::Bolt;
        if (const std::optional<Weapons::Gun> gun = Weapons::gunFromName(name))
            return kindOf(*gun);
        return std::nullopt;
    }

    std::optional<BlasterModelName> parseBlasterModelPath(std::string_view normalizedPath)
    {
        if (!Misc::StringUtils::ciStartsWith(normalizedPath, sModelDirectory))
            return std::nullopt;
        std::string_view name = normalizedPath.substr(sModelDirectory.size());
        const std::string suffix = "." + std::string(sBlasterModelExtension);
        if (!Misc::StringUtils::ciEndsWith(name, suffix))
            return std::nullopt;
        name.remove_suffix(suffix.size());
        BlasterModelName result;
        if (const std::size_t slash = name.find('/'); slash != std::string_view::npos)
        {
            // <gun>.<hold>[.view]/<mesh>
            const std::string_view mesh = name.substr(slash + 1);
            std::string_view head = name.substr(0, slash);
            const std::string view = "." + std::string(sViewPart);
            if (Misc::StringUtils::ciEndsWith(head, view))
            {
                result.mView = true;
                head.remove_suffix(view.size());
            }
            const std::size_t point = head.find('.');
            if (mesh.empty() || point == std::string_view::npos)
                return std::nullopt;
            const std::string_view holdName = head.substr(point + 1);
            const auto hold = std::find_if(sHolds.begin(), sHolds.end(),
                [&](const auto& entry) { return Misc::StringUtils::ciEqual(entry.first, holdName); });
            result.mGun = Weapons::gunFromName(head.substr(0, point));
            if (hold == sHolds.end() || !result.mGun)
                return std::nullopt;
            result.mHold = hold->second;
            result.mKind = kindOf(*result.mGun);
            result.mMesh = "meshes/" + std::string(mesh) + ".nif";
            return result;
        }
        const std::size_t dot = name.find('.');
        const std::string_view first = name.substr(0, dot);
        std::string_view part;
        if (dot != std::string_view::npos)
        {
            part = name.substr(dot + 1);
            if (part.empty() || part.find('.') != std::string_view::npos)
                return std::nullopt;
        }
        if (Misc::StringUtils::ciEqual(first, sBoltName))
        {
            result.mKind = BlasterModelKind::Bolt;
            // <colour>[-<length %>-<width %>]
            const std::size_t dash = part.find('-');
            result.mColor = Misc::StringUtils::lowerCase(part.substr(0, dash));
            if (dash != std::string_view::npos)
            {
                const std::string_view sizes = part.substr(dash + 1);
                const std::size_t second = sizes.find('-');
                if (second == std::string_view::npos)
                    return std::nullopt;
                const std::optional<int> length = parsePercent(sizes.substr(0, second));
                const std::optional<int> width = parsePercent(sizes.substr(second + 1));
                if (!length || !width || result.mColor.empty())
                    return std::nullopt;
                result.mLength = static_cast<float>(*length) / 100.f;
                result.mWidth = static_cast<float>(*width) / 100.f;
            }
            return result;
        }
        const std::optional<Weapons::Gun> gun = Weapons::gunFromName(first);
        if (!gun)
            return std::nullopt;
        result.mGun = gun;
        result.mKind = kindOf(*gun);
        if (!part.empty())
        {
            if (!Misc::StringUtils::ciEqual(part, sViewPart))
                return std::nullopt;
            result.mView = true;
        }
        return result;
    }

    namespace
    {
        std::optional<BlasterModelName> parseRecordModel(std::string_view model)
        {
            if (!Misc::StringUtils::ciEndsWith(model, "." + std::string(sBlasterModelExtension)))
                return std::nullopt;
            std::string path = Misc::StringUtils::lowerCase(model);
            std::replace(path.begin(), path.end(), '\\', '/');
            constexpr std::string_view meshes = "meshes/";
            if (!path.starts_with(meshes))
                path.insert(0, meshes);
            return parseBlasterModelPath(path);
        }
    }

    std::optional<BlasterModelKind> blasterModelKind(std::string_view model)
    {
        const std::optional<BlasterModelName> name = parseRecordModel(model);
        if (!name)
            return std::nullopt;
        return name->mKind;
    }

    std::optional<Weapons::Gun> blasterGun(std::string_view model)
    {
        const std::optional<BlasterModelName> name = parseRecordModel(model);
        if (!name || name->mView)
            return std::nullopt;
        return name->mGun;
    }

    bool isBlasterGunModel(std::string_view model)
    {
        return blasterGun(model).has_value();
    }

    std::string blasterBoltModelPath(std::string_view color, float length, float width)
    {
        std::string path(sModelDirectory);
        path += sBoltName;
        const bool sized = toPercent(length) != 100 || toPercent(width) != 100;
        if (!color.empty() || sized)
        {
            path += '.';
            path += color.empty() ? std::string("red") : Misc::StringUtils::lowerCase(color);
        }
        if (sized)
        {
            path += '-';
            path += std::to_string(toPercent(length));
            path += '-';
            path += std::to_string(toPercent(width));
        }
        path += '.';
        path += sBlasterModelExtension;
        return path;
    }

    std::string blasterBoltModelPath(const Weapons::FireMode& mode)
    {
        return blasterBoltModelPath(Weapons::boltColourName(mode), mode.mBoltLength, mode.mBoltWidth);
    }

    Weapons::Shot blasterShot(const Weapons::FireMode& mode, float charge)
    {
        Weapons::Shot shot = Weapons::makeShot(mode, charge);
        shot.mBoltModel = blasterBoltModelPath(mode);
        return shot;
    }

    std::string blasterViewModelPath(Weapons::Gun gun)
    {
        std::string path(sModelDirectory);
        path += Weapons::gunSpec(gun).mName;
        path += '.';
        path += sViewPart;
        path += '.';
        path += sBlasterModelExtension;
        return path;
    }

    std::string blasterViewModelPath(std::string_view model)
    {
        const std::optional<BlasterModelName> name = parseRecordModel(model);
        if (!name || !name->mGun || name->mView)
            return {};
        if (name->mMesh.empty())
            return blasterViewModelPath(*name->mGun);
        const auto hold = std::find_if(
            sHolds.begin(), sHolds.end(), [&](const auto& entry) { return entry.second == name->mHold; });
        std::string path(sModelDirectory);
        path += Weapons::gunSpec(*name->mGun).mName;
        path += '.';
        path += hold->first;
        path += '.';
        path += sViewPart;
        path += std::string_view(name->mMesh).substr(6, name->mMesh.size() - 6 - 4); // "/<mesh>"
        path += '.';
        path += sBlasterModelExtension;
        return path;
    }

    namespace
    {
        /// The angle (radians, from +X toward `up`) that most of the long edges lying in the plane of
        /// `along` and `up` share, between `least` and `most` degrees; 0 if there are none.
        float sharedEdgeAngle(const std::vector<osg::Vec3f>& triangles, int along, int up, float least, float most)
        {
            constexpr int perDegree = 2;
            const int side = 3 - along - up;
            std::vector<double> votes(static_cast<std::size_t>((most - least) * perDegree) + 1, 0.0);
            for (std::size_t t = 0; t + 2 < triangles.size(); t += 3)
                for (std::size_t k = 0; k < 3; ++k)
                {
                    osg::Vec3f edge = triangles[t + (k + 1) % 3] - triangles[t + k];
                    if (edge[along] < 0.f)
                        edge = -edge;
                    const float length = std::hypot(edge[along], edge[up]);
                    if (length < 1.f || std::abs(edge[side]) > length * 0.3f)
                        continue;
                    const float angle = osg::RadiansToDegrees(std::atan2(edge[up], edge[along]));
                    const int bin = static_cast<int>(std::lround((angle - least) * perDegree));
                    if (bin >= 0 && bin < static_cast<int>(votes.size()))
                        votes[static_cast<std::size_t>(bin)] += static_cast<double>(length) * length;
                }
            double best = 0.0;
            float found = 0.f;
            const auto at = [&](int bin) {
                return bin < 0 || bin >= static_cast<int>(votes.size()) ? 0.0 : votes[static_cast<std::size_t>(bin)];
            };
            for (int bin = 0; bin < static_cast<int>(votes.size()); ++bin)
            {
                const double score = at(bin) + 0.7 * (at(bin - 1) + at(bin + 1)) + 0.3 * (at(bin - 2) + at(bin + 2));
                if (score > best)
                {
                    best = score;
                    found = least + static_cast<float>(bin) / perDegree;
                }
            }
            return osg::DegreesToRadians(found);
        }

        std::vector<osg::Vec3f> turned(const std::vector<osg::Vec3f>& points, const osg::Matrixf& matrix)
        {
            std::vector<osg::Vec3f> result;
            result.reserve(points.size());
            for (const osg::Vec3f& point : points)
                result.push_back(point * matrix);
            return result;
        }

        struct CollectCorners
        {
            std::vector<osg::Vec3f>* mCorners = nullptr;
            osg::Matrixf mMatrix;
            void operator()(const osg::Vec3& a, const osg::Vec3& b, const osg::Vec3& c, bool = false)
            {
                for (const osg::Vec3& corner : { a, b, c })
                    mCorners->push_back(osg::Vec3f(corner) * mMatrix);
            }
        };

        /// A game mesh's triangles in its own space; its arrow's place is renamed, so that no
        /// cell is stuck on the barrel as a bolt on a crossbow.
        struct ReadGunMesh : osg::NodeVisitor
        {
            ReadGunMesh()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }
            void apply(osg::Node& node) override
            {
                if (Misc::StringUtils::ciEqual(node.getName(), "ArrowBone"))
                    node.setName("Jediwind No Arrow");
                traverse(node);
            }
            void apply(osg::Drawable& drawable) override
            {
                if (drawable.asGeometry() == nullptr)
                    return;
                osg::TriangleFunctor<CollectCorners> functor;
                functor.mCorners = &mCorners;
                functor.mMatrix = osg::Matrixf(osg::computeLocalToWorld(getNodePath()));
                drawable.accept(functor);
            }
            std::vector<osg::Vec3f> mCorners;
        };

        osg::ref_ptr<osg::MatrixTransform> markerNode(std::string_view name, const osg::Matrixf& matrix)
        {
            // Marked as changing: an empty node is dropped otherwise when the model is tidied for use.
            osg::ref_ptr<osg::MatrixTransform> node = new osg::MatrixTransform(matrix);
            node->setName(std::string(name));
            node->setDataVariance(osg::Object::DYNAMIC);
            return node;
        }
    }

    osg::Matrixf gunMeshFrame(const std::vector<osg::Vec3f>& triangles, GunMeshHold hold)
    {
        // Rows: where the mesh's own X, Y and Z go.
        osg::Matrixf frame;
        switch (hold)
        {
            case GunMeshHold::Crossbow:
                frame = osg::Matrixf(0, 0, -1, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 0, 1);
                break;
            case GunMeshHold::Bow:
                frame = osg::Matrixf(1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1);
                break;
            case GunMeshHold::Flipped:
                frame = osg::Matrixf(0, 1, 0, 0, 1, 0, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1);
                break;
        }
        // Starwind's rifles point 15 to 30 degrees down in their files, to suit Morrowind's crossbow pose.
        const float pitch = sharedEdgeAngle(turned(triangles, frame), 0, 2, -40.f, 20.f);
        frame = frame * osg::Matrixf::rotate(pitch, osg::Vec3f(0, 1, 0));
        const float yaw = sharedEdgeAngle(turned(triangles, frame), 0, 1, -10.f, 10.f);
        return frame * osg::Matrixf::rotate(-yaw, osg::Vec3f(0, 0, 1));
    }

    osg::Vec3f gunMeshMuzzle(const std::vector<osg::Vec3f>& triangles, const osg::Matrixf& frame)
    {
        const std::vector<osg::Vec3f> points = turned(triangles, frame);
        if (points.empty())
            return osg::Vec3f();
        float front = points.front().x();
        for (const osg::Vec3f& point : points)
            front = std::max(front, point.x());
        osg::BoundingBox end;
        for (const osg::Vec3f& point : points)
            if (point.x() > front - 1.f)
                end.expandBy(point);
        return osg::Vec3f(front, end.center().y(), end.center().z());
    }

    std::vector<std::string_view> blasterGunSources(Weapons::Gun gun)
    {
        // The Bryar pistol is not in every install's first archive: Jedi Academy's own pistol then.
        if (gun == Weapons::Gun::BryarPistol)
            return { Weapons::gunSpec(gun).mWorldModel, Weapons::gunSpec(Weapons::Gun::BlasterPistol).mWorldModel };
        return { Weapons::gunSpec(gun).mWorldModel };
    }

    std::vector<std::string_view> blasterGunSources(BlasterModelKind kind)
    {
        switch (kind)
        {
            case BlasterModelKind::Pistol:
                return blasterGunSources(Weapons::Gun::BryarPistol);
            case BlasterModelKind::Rifle:
                return blasterGunSources(Weapons::Gun::Blaster);
            case BlasterModelKind::Bolt:
                break;
        }
        return {};
    }

    std::string_view blasterFireSound(BlasterModelKind kind)
    {
        return Weapons::gunSpec(kind == BlasterModelKind::Rifle ? Weapons::Gun::Blaster : Weapons::Gun::BryarPistol)
            .mPrimary.mFireSound;
    }

    namespace
    {
        /// The level line a gun's model is longest along (the principal axis of its vertices, seen
        /// from above), pointing the way `side` does; `side` itself if the two are over 35 degrees
        /// apart (a bowcaster is wider than it is long) or the model has nothing to measure.
        osg::Vec3f blasterBarrelLine(osg::Node& body, const osg::Vec3f& side)
        {
            struct Collect : osg::NodeVisitor
            {
                Collect()
                    : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
                {
                }
                void apply(osg::Drawable& drawable) override
                {
                    const osg::Geometry* geometry = drawable.asGeometry();
                    const auto* positions
                        = geometry ? dynamic_cast<const osg::Vec3Array*>(geometry->getVertexArray()) : nullptr;
                    if (positions)
                        mPoints.insert(mPoints.end(), positions->begin(), positions->end());
                }
                std::vector<osg::Vec3f> mPoints;
            } collect;
            body.accept(collect);
            if (collect.mPoints.size() < 3)
                return side;
            double mx = 0, my = 0;
            for (const osg::Vec3f& p : collect.mPoints)
            {
                mx += p.x();
                my += p.y();
            }
            mx /= static_cast<double>(collect.mPoints.size());
            my /= static_cast<double>(collect.mPoints.size());
            double xx = 0, xy = 0, yy = 0;
            for (const osg::Vec3f& p : collect.mPoints)
            {
                const double x = p.x() - mx, y = p.y() - my;
                xx += x * x;
                xy += x * y;
                yy += y * y;
            }
            const double angle = 0.5 * std::atan2(2.0 * xy, xx - yy);
            osg::Vec3f line(static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle)), 0.f);
            osg::Vec3f level(side.x(), side.y(), 0.f);
            if (level.normalize() < 1e-4f)
                return side;
            if (line * level < 0.f)
                line = -line;
            return line * level >= 0.82f ? line : level;
        }
    }

    osg::Matrixf blasterBarrelTurn(const osg::Vec3f& muzzle)
    {
        // Jedi Academy's guns lie along one of their own horizontal axes (most along -Y) with
        // +Z up and the grip at the origin. Turned about that up axis by quarter turns until
        // the muzzle is ahead on +X, the barrel points where the blaster poses aim once they
        // have turned the weapon in the hand (Combat::blasterGripPitch).
        if (std::abs(muzzle.x()) < 1e-3f && std::abs(muzzle.y()) < 1e-3f)
            return osg::Matrixf::rotate(osg::PI_2f, osg::Vec3f(0, 0, 1));
        // A line along an axis is turned by whole quarters; one found askew (blasterBarrelLine) exactly.
        return osg::Matrixf::rotate(-std::atan2(muzzle.y(), muzzle.x()), osg::Vec3f(0, 0, 1));
    }

    osg::ref_ptr<osg::Node> buildBlasterBolt(const osg::Vec4f& color, float length, float width)
    {
        // A short, thin saber blade (a white core in a glow of the colour), turned to lie along
        // +Y about the origin: where Morrowind's projectiles point.
        const float boltLength = sBoltLength * std::max(length, 0.01f);
        const float thickness = sBoltThickness * std::max(width, 0.01f);
        osg::ref_ptr<osg::MatrixTransform> root = new osg::MatrixTransform;
        root->setName("Jediwind Blaster Bolt");
        root->setMatrix(osg::Matrixf::translate(0.f, 0.f, -boltLength * 0.5f)
            * osg::Matrixf::scale(thickness, thickness, 1.f)
            * osg::Matrixf::rotate(-osg::PI_2f, osg::Vec3f(1, 0, 0))
            * osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * sJediAcademyToMorrowind));
        root->addChild(buildBlade(boltLength, color));
        return root;
    }

    osg::ref_ptr<osg::Node> loadBlasterModel(std::string_view normalizedPath, const VFS::Manager& vfs,
        Resource::ImageManager& imageManager,
        const std::function<osg::ref_ptr<osg::Node>(std::string_view mesh)>& loadMesh)
    {
        const std::optional<BlasterModelName> name = parseBlasterModelPath(normalizedPath);
        if (!name)
            throw std::runtime_error("not a blaster model path: " + std::string(normalizedPath));
        osg::ref_ptr<osg::Group> group = new osg::Group;
        group->setName(std::string(normalizedPath));
        if (name->mKind == BlasterModelKind::Bolt)
        {
            group->addChild(buildBlasterBolt(
                bladeColor(name->mColor.empty() ? std::string_view("red") : std::string_view(name->mColor)),
                name->mLength, name->mWidth));
            return group;
        }
        const Weapons::Gun gun = name->mGun.value();
        const Weapons::GunSpec& spec = Weapons::gunSpec(gun);
        if (!name->mMesh.empty())
        {
            const osg::ref_ptr<osg::Node> mesh = loadMesh(name->mMesh);
            if (!mesh)
                throw std::runtime_error("no mesh " + name->mMesh);
            ReadGunMesh read;
            mesh->accept(read);
            const osg::Matrixf frame = gunMeshFrame(read.mCorners, name->mHold);
            const osg::Vec3f muzzle = gunMeshMuzzle(read.mCorners, frame);
            Log(Debug::Verbose) << "Jediwind: gun " << name->mMesh << " fires as " << spec.mName << ", barrel along "
                                << osg::Matrixf::transform3x3(osg::Vec3f(1, 0, 0), osg::Matrixf::inverse(frame))
                                << " of its file, muzzle " << muzzle;
            if (name->mView)
            {
                osg::ref_ptr<osg::MatrixTransform> held = new osg::MatrixTransform(frame
                    * osg::Matrixf::scale(osg::Vec3f(1, 1, 1) / sJediAcademyToMorrowind)
                    * osg::Matrixf::translate(Weapons::gunMeshViewPlace(spec.mGrip)));
                held->setName("Jediwind View Hand");
                held->addChild(mesh);
                group->addChild(held);
                return group;
            }
            group->addChild(mesh);
            group->addChild(markerNode(sMuzzleNodeName, osg::Matrixf::translate(muzzle * osg::Matrixf::inverse(frame))));
            group->addChild(markerNode(sGunFrameNodeName, frame));
            return group;
        }
        if (name->mView)
        {
            group->addChild(Weapons::loadViewWeapon(gun, vfs, imageManager));
            return group;
        }

        std::string glmPath;
        for (std::string_view source : blasterGunSources(gun))
        {
            glmPath = findJediAcademyFile(vfs, source, {});
            if (!glmPath.empty())
                break;
        }
        if (glmPath.empty())
            throw std::runtime_error(
                "blaster '" + std::string(spec.mName) + "': no model in the Jedi Academy install");
        const Files::IStreamPtr stream = vfs.get(VFS::Path::Normalized(glmPath));
        const std::vector<char> bytes{ std::istreambuf_iterator<char>(*stream), std::istreambuf_iterator<char>() };
        const Ghoul2::GlmFile glm = Ghoul2::GlmFile::parse(BinaryView(bytes.data(), bytes.size()), glmPath);

        const Ghoul2::GlmTextureLoader loadTexture = [&](std::string_view shader) -> osg::ref_ptr<osg::Texture2D> {
            const std::string file = findJediAcademyFile(vfs, shader, { ".tga", ".jpg", ".png" });
            if (file.empty())
                return nullptr;
            osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(imageManager.getImage(VFS::Path::Normalized(file)));
            texture->setWrap(osg::Texture::WRAP_S, osg::Texture::REPEAT);
            texture->setWrap(osg::Texture::WRAP_T, osg::Texture::REPEAT);
            return texture;
        };

        const int flash = glm.findSurface("*flash");
        const osg::Vec3f muzzleAt = flash >= 0 ? osg::Vec3f(bladeFrame(glm.getTag(flash)).getTrans()) : osg::Vec3f();
        osg::ref_ptr<osg::MatrixTransform> root = new osg::MatrixTransform;
        root->setName("Jediwind Blaster");
        osg::ref_ptr<osg::Node> body = Ghoul2::buildRigidGlm(glm, 0, loadTexture, false);
        // Which way the barrel lies: along the longer of the model's two level sides, toward
        // the end the muzzle is nearer. (The muzzle's own place alone does not say: a gun
        // fired from the shoulder has its muzzle well off the line through its grip.)
        osg::Vec3f barrel = muzzleAt;
        osg::ComputeBoundsVisitor bounds;
        body->accept(bounds);
        const osg::BoundingBox box = bounds.getBoundingBox();
        if (box.valid())
        {
            const bool alongX = box.xMax() - box.xMin() > box.yMax() - box.yMin();
            const osg::Vec3f from = muzzleAt - box.center();
            barrel = alongX ? osg::Vec3f(from.x() < 0.f ? -1.f : 1.f, 0.f, 0.f)
                            : osg::Vec3f(0.f, from.y() < 0.f ? -1.f : 1.f, 0.f);
        }
        Log(Debug::Verbose) << "Jediwind: gun " << glmPath << " muzzle " << muzzleAt << ", box " << box.xMin() << ' '
                            << box.yMin() << ' ' << box.zMin() << " .. " << box.xMax() << ' ' << box.yMax() << ' '
                            << box.zMax() << ", barrel along " << barrel;
        // Some of the guns lie a little askew in their own files (the disruptor, the rocket launcher,
        // the Tusken rifle): the barrel is then the line the model is longest along, when that is near
        // the side found above.
        barrel = blasterBarrelLine(*body, barrel);
        root->setMatrix(blasterBarrelTurn(barrel) * osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * sJediAcademyToMorrowind));
        root->addChild(body);
        if (flash >= 0)
        {
            osg::ref_ptr<osg::MatrixTransform> muzzle = new osg::MatrixTransform;
            muzzle->setName(std::string(sMuzzleNodeName));
            // Beside the body, with the body's own turn and scale in its matrix, and marked as changing: an
            // empty node below the body's transform is dropped when the model is tidied for use, and every
            // NPC shot then started at the hand.
            muzzle->setMatrix(osg::Matrixf::translate(muzzleAt) * root->getMatrix());
            muzzle->setDataVariance(osg::Object::DYNAMIC);
            group->addChild(muzzle);
        }
        group->addChild(root);
        return group;
    }
}
