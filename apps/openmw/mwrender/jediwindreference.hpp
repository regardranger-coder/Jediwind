#ifndef OPENMW_MWRENDER_JEDIWINDREFERENCE_H
#define OPENMW_MWRENDER_JEDIWINDREFERENCE_H

#include <components/jediwind/ghoul2/glmskin.hpp>
#include <components/jediwind/retarget/scenedriver.hpp>

#include <osg/MatrixTransform>
#include <osg/observer_ptr>
#include <osg/ref_ptr>

#include <memory>
#include <string>
#include <vector>

namespace Resource
{
    class ResourceSystem;
}

namespace MWRender
{
    /// Debug reference model (milestone 7): a Jedi Academy character mesh,
    /// skinned on the CPU by the very pose an actor's driver retargets, drawn
    /// beside the actor so the two can be compared frame by frame. Never
    /// replaces the Morrowind character. Enabled by JEDIWIND_REFERENCE_MODEL:
    /// "1" for Kyle, or a Jedi Academy model path such as
    /// "models/players/jedi_hf/model.glm".
    class JediwindReference
    {
    public:
        /// The model path the environment asks for, or empty (disabled).
        static std::string requestedModel();

        /// Loads the mesh; nullptr (after logging why) when it cannot.
        static std::unique_ptr<JediwindReference> create(
            Resource::ResourceSystem& resourceSystem, const std::string& model, osg::Group& parent);
        ~JediwindReference();

        /// Poses the mesh from the driver's last pose; hidden while the driver
        /// is inactive.
        void update(const ::Jediwind::Retarget::SceneDriver* driver);

    private:
        JediwindReference() = default;
        std::unique_ptr<::Jediwind::Ghoul2::SkinnedGlm> mSkin;
        osg::ref_ptr<osg::MatrixTransform> mNode;
        osg::observer_ptr<osg::Group> mParent;
        std::vector<::Jediwind::Ghoul2::Matrix3x4> mSkinning;
        /// The face bones (jaw, lips, eyes, brows) take their pose relative to the
        /// cranium from the neutral facial sequence: body sequences leave the
        /// jaw and lips open. Empty until the first update.
        std::vector<char> mFace;
        std::vector<::Jediwind::Ghoul2::Matrix3x4> mFaceRelative;
        int mCranium = -1;
        bool mFaceReady = false;
    };
}

#endif
