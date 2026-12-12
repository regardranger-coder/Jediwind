#include "viewweapon.hpp"

#include <components/jediwind/saber/saberloader.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>

#include <osg/Geometry>
#include <osg/MatrixTransform>
#include <osg/Texture2D>

#include <array>
#include <iterator>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace Jediwind::Weapons
{
    namespace
    {
        std::vector<char> readFile(const VFS::Manager& vfs, const std::string& path)
        {
            const Files::IStreamPtr stream = vfs.get(VFS::Path::Normalized(path));
            return { std::istreambuf_iterator<char>(*stream), std::istreambuf_iterator<char>() };
        }

        std::optional<Md3File> findMd3(const VFS::Manager& vfs, std::string_view jediAcademyPath)
        {
            const std::string path = Saber::findJediAcademyFile(vfs, jediAcademyPath, {});
            if (path.empty())
                return std::nullopt;
            const std::vector<char> bytes = readFile(vfs, path);
            return Md3File::parse(BinaryView(bytes.data(), bytes.size()), path);
        }

        /// Whether the triangles of a frame wind clockwise seen from where their normals point.
        bool windsClockwise(const Md3Surface& surface, std::size_t frame)
        {
            const std::vector<Md3Vertex>& vertices = surface.mFrames[frame];
            int agree = 0;
            for (const auto& t : surface.mTriangles)
            {
                const osg::Vec3f face = (vertices[t[1]].mPosition - vertices[t[0]].mPosition)
                    ^ (vertices[t[2]].mPosition - vertices[t[0]].mPosition);
                const osg::Vec3f normal = vertices[t[0]].mNormal + vertices[t[1]].mNormal + vertices[t[2]].mNormal;
                agree += face * normal >= 0.f ? 1 : -1;
            }
            return agree < 0;
        }

        std::string insertBeforeExtension(std::string_view path, std::string_view suffix)
        {
            const std::size_t dot = path.rfind('.');
            const std::size_t slash = path.find_last_of("/\\");
            if (dot == std::string_view::npos || (slash != std::string_view::npos && dot < slash))
                return std::string(path) + std::string(suffix);
            return std::string(path.substr(0, dot)) + std::string(suffix) + std::string(path.substr(dot));
        }
    }

    const GunData& installedGun(Gun gun, const VFS::Manager& vfs)
    {
        static std::mutex sMutex;
        static std::unique_ptr<std::array<GunData, sGunCount>> sGuns;
        const std::lock_guard<std::mutex> lock(sMutex);
        if (!sGuns)
        {
            std::vector<WeaponBlock> blocks;
            const std::string path = Saber::findJediAcademyFile(vfs, sWeaponDataPath, {});
            if (!path.empty())
            {
                const std::vector<char> text = readFile(vfs, path);
                blocks = parseWeaponData(std::string_view(text.data(), text.size()));
            }
            sGuns = std::make_unique<std::array<GunData, sGunCount>>();
            for (const GunSpec& spec : gunSpecs())
                (*sGuns)[static_cast<std::size_t>(spec.mGun)]
                    = applyWeaponData(spec, findWeaponBlock(blocks, spec.mWeaponType));
        }
        return sGuns->at(static_cast<std::size_t>(gun));
    }

    osg::ref_ptr<osg::Group> buildMd3(const Md3File& model, std::size_t frame, const Ghoul2::GlmTextureLoader& loadTexture)
    {
        osg::ref_ptr<osg::Group> root = new osg::Group;
        if (frame >= model.frameCount())
            frame = 0;
        for (const Md3Surface& surface : model.surfaces())
        {
            if (surface.mTriangles.empty() || surface.mFrames.empty())
                continue;
            const std::vector<Md3Vertex>& vertices = surface.mFrames[frame];
            osg::ref_ptr<osg::Vec3Array> positions = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec2Array> texCoords = new osg::Vec2Array;
            positions->reserve(vertices.size());
            normals->reserve(vertices.size());
            texCoords->reserve(vertices.size());
            for (std::size_t v = 0; v < vertices.size(); ++v)
            {
                positions->push_back(vertices[v].mPosition);
                normals->push_back(vertices[v].mNormal);
                // As stored: the images these models use come with their first row at the top.
                texCoords->push_back(surface.mTexCoords[v]);
            }
            const bool clockwise = windsClockwise(surface, frame);
            osg::ref_ptr<osg::DrawElementsUInt> elements = new osg::DrawElementsUInt(GL_TRIANGLES);
            elements->reserve(surface.mTriangles.size() * 3);
            for (const auto& t : surface.mTriangles)
            {
                elements->push_back(t[0]);
                elements->push_back(clockwise ? t[2] : t[1]);
                elements->push_back(clockwise ? t[1] : t[2]);
            }
            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setName(surface.mName);
            geometry->setVertexArray(positions);
            geometry->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
            geometry->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);
            geometry->addPrimitiveSet(elements);
            if (loadTexture && !surface.mShader.empty())
                if (osg::ref_ptr<osg::Texture2D> texture = loadTexture(surface.mShader))
                    geometry->getOrCreateStateSet()->setTextureAttributeAndModes(0, texture, osg::StateAttribute::ON);
            root->addChild(geometry);
        }
        return root;
    }

    std::string viewHandPath(std::string_view viewModel)
    {
        return insertBeforeExtension(viewModel, "_hand");
    }

    std::string viewBarrelPath(std::string_view viewModel, int index)
    {
        return insertBeforeExtension(viewModel, index <= 0 ? std::string("_barrel") : "_barrel" + std::to_string(index + 1));
    }

    osg::ref_ptr<osg::Group> loadViewWeapon(Gun gun, const VFS::Manager& vfs, Resource::ImageManager& imageManager)
    {
        const GunData& data = installedGun(gun, vfs);
        std::optional<Md3File> weapon = findMd3(vfs, data.mViewModel);
        // A weapons.dat changed by a mod may name a model that is not there: the retail one then.
        if (!weapon && data.mViewModel != data.mSpec.mViewModel)
            weapon = findMd3(vfs, data.mSpec.mViewModel);
        if (!weapon)
            throw std::runtime_error("gun '" + std::string(data.mSpec.mName) + "': no first-person model "
                + data.mViewModel + " in the Jedi Academy install");

        const Ghoul2::GlmTextureLoader loadTexture = [&](std::string_view shader) -> osg::ref_ptr<osg::Texture2D> {
            const std::string file = Saber::findJediAcademyFile(vfs, shader, { ".tga", ".jpg", ".png" });
            if (file.empty())
                return nullptr;
            osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(imageManager.getImage(VFS::Path::Normalized(file)));
            texture->setWrap(osg::Texture::WRAP_S, osg::Texture::REPEAT);
            texture->setWrap(osg::Texture::WRAP_T, osg::Texture::REPEAT);
            return texture;
        };

        // The "_hand" model has no surfaces: only where the gun sits in view (its first
        // frame is the gun at rest).
        osg::Matrixf place = osg::Matrixf::translate(sDefaultViewPlace);
        if (const std::optional<Md3File> hand = findMd3(vfs, viewHandPath(data.mViewModel)))
            if (const Md3Tag* tag = hand->findTag("tag_weapon"))
            {
                place = tag->matrix();
                // A gun Jedi Academy never puts in the player's view (the Tusken rifle) has a hand
                // that holds it at the eye itself: it keeps the turn, and sits where guns sit.
                if (tag->mOrigin.length() < 4.f)
                    place.setTrans(sDefaultViewPlace);
            }

        osg::ref_ptr<osg::Group> root = new osg::Group;
        root->setName("Jediwind View Weapon");
        osg::ref_ptr<osg::MatrixTransform> held = new osg::MatrixTransform(place);
        held->setName("Jediwind View Hand");
        root->addChild(held);
        held->addChild(buildMd3(*weapon, 0, loadTexture));

        osg::Matrixf barrelPlace;
        if (const Md3Tag* tag = weapon->findTag("tag_barrel"))
            barrelPlace = tag->matrix();
        for (int i = 0; i < data.mBarrels; ++i)
            if (const std::optional<Md3File> barrel = findMd3(vfs, viewBarrelPath(data.mViewModel, i)))
            {
                osg::ref_ptr<osg::MatrixTransform> node = new osg::MatrixTransform(barrelPlace);
                node->addChild(buildMd3(*barrel, 0, loadTexture));
                held->addChild(node);
            }

        osg::ref_ptr<osg::MatrixTransform> muzzle = new osg::MatrixTransform;
        muzzle->setName(std::string(sViewMuzzleNodeName));
        if (const Md3Tag* tag = weapon->findTag("tag_flash"))
            muzzle->setMatrix(osg::Matrixf::translate(tag->mOrigin));
        held->addChild(muzzle);
        return root;
    }
}
