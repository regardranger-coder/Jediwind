#include "jediwindsaberfx.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/effects/effectfile.hpp>
#include <components/jediwind/effects/effectinstance.hpp>
#include <components/jediwind/effects/effectloader.hpp>
#include <components/misc/rng.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/settings/values.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwbase/world.hpp"
#include "../mwphysics/collisiontype.hpp"
#include "../mwphysics/raycasting.hpp"
#include "../mwrender/animation.hpp"
#include "../mwworld/cellref.hpp"

#include <algorithm>
#include <string>

namespace MWMechanics
{
    namespace
    {
        // Jedi Academy's effects for a blade meeting a body, a blade, and the world.
        constexpr std::string_view sCutEffect = "effects/saber/saber_cut.efx";
        constexpr std::string_view sBlockEffect = "effects/saber/saber_block.efx";
        constexpr std::string_view sWallEffect = "effects/sparks/spark_nosnd.efx";

        /// Burn marks: how wide (about a lit blade's glow across) and how
        /// far apart along the path of a blade dragged over a surface.
        constexpr float sMarkSize = 16.f;
        constexpr float sMarkSpacing = 3.f;
        /// A blade that left its last mark further away than this jumped
        /// (a new swing): the marks between are not filled in.
        constexpr float sMarkJoin = 60.f;
        constexpr int sMaxMarksPerFrame = 20;
        /// How far either side of a surface a filled-in mark looks for it.
        constexpr float sProbe = 4.f;
        /// Seconds between spark bursts, and between wall-hit sounds, while a blade stays in a wall.
        constexpr float sSparkInterval = 0.08f;
        constexpr float sSoundInterval = 0.4f;

        const osg::Vec3f sUp(0.f, 0.f, 1.f);

        void spawn(std::string_view path, const osg::Vec3f& where, const osg::Vec3f& axis)
        {
            if (const Jediwind::Effects::EffectFile* effect = findJediwindEffect(path))
                MWBase::Environment::get().getWorld()->spawnJediwindEffect(*effect, where, axis);
        }

        /// A burn mark on the victim where the attacker's blade cut them. Its streak
        /// runs the way the blade swept: across the blade, round the body (`out` points
        /// out of the body at the cut).
        void jediwindBodyMark(
            const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& out)
        {
            MWBase::World* world = MWBase::Environment::get().getWorld();
            MWRender::Animation* body = world->getAnimation(victim);
            const MWRender::Animation* blade = world->getAnimation(attacker);
            if (body == nullptr || blade == nullptr)
                return;
            const std::vector<Jediwind::Saber::LitBlade> blades = blade->getJediwindLitBlades();
            if (blades.empty())
                return;
            osg::Vec3f axis = blades.front().mTip - blades.front().mBase;
            osg::Vec3f along = axis ^ out;
            if (along.normalize() < 1e-3f)
                along = axis;
            body->addJediwindBodyMark(where, along);
        }
    }

    const Jediwind::Effects::EffectFile* findJediwindEffect(std::string_view path)
    {
        static std::map<std::string, std::optional<Jediwind::Effects::EffectFile>, std::less<>> cache;
        auto it = cache.find(path);
        if (it == cache.end())
        {
            std::optional<Jediwind::Effects::EffectFile> loaded = Jediwind::Effects::loadEffectFile(
                *MWBase::Environment::get().getResourceSystem()->getVFS(), path);
            if (!loaded)
                Log(Debug::Info) << "Jediwind: no " << path << ", its effect is left out";
            it = cache.emplace(std::string(path), std::move(loaded)).first;
        }
        return it->second ? &*it->second : nullptr;
    }

    void playJediwindSaberSound(const MWWorld::Ptr& actor, std::string_view stem, int count)
    {
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        const std::string name = "sound/weapons/saber/" + std::string(stem)
            + std::to_string(1 + Misc::Rng::rollDice(std::max(count, 1), prng)) + ".wav";
        const std::string sound
            = Jediwind::Effects::findEffectSound(*MWBase::Environment::get().getResourceSystem()->getVFS(), name);
        if (!sound.empty())
            MWBase::Environment::get().getSoundManager()->playSound3D(actor, VFS::Path::Normalized(sound), 1.f, 1.f);
    }

    bool hasJediwindLitBlade(const MWWorld::Ptr& actor)
    {
        const MWRender::Animation* animation = MWBase::Environment::get().getWorld()->getAnimation(actor);
        return animation != nullptr && !animation->getJediwindLitBlades().empty();
    }

    void jediwindBladeImpact(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, const osg::Vec3f& where,
        JediwindBladeImpact impact)
    {
        if (!hasJediwindLitBlade(attacker))
            return;
        // The effect points out of the body, from its middle to the hit.
        MWBase::World* world = MWBase::Environment::get().getWorld();
        osg::Vec3f middle = victim.getRefData().getPosition().asVec3();
        middle.z() += world->getHalfExtents(victim).z();
        osg::Vec3f out = where - middle;
        if (out.normalize() == 0.f)
            out = sUp;
        switch (impact)
        {
            case JediwindBladeImpact::Cut:
                // The cut effect's own sound is left out: Jedi Academy's body-hit sounds fit a blade.
                spawn(sCutEffect, where, out);
                playJediwindSaberSound(victim, "saberhit", 3);
                if (Settings::jediwind().mSaberBodyMarks)
                    jediwindBodyMark(attacker, victim, where, out);
                break;
            case JediwindBladeImpact::Blocked:
                spawn(sBlockEffect, where, out);
                playJediwindSaberSound(victim, "saberblock", 9);
                break;
            case JediwindBladeImpact::Parried:
                // The parry plays its own block sound.
                spawn(sBlockEffect, where, out);
                break;
        }
    }

    void JediwindSaberContact::update(
        const MWWorld::Ptr& actor, const std::vector<Jediwind::Saber::LitBlade>& blades, float duration)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const bool trails = Settings::jediwind().mSaberTrails;
        const bool marks = Settings::jediwind().mSaberWallMarks;
        for (std::size_t i = 0; i < blades.size(); ++i)
        {
            const Jediwind::Saber::LitBlade& lit = blades[i];
            if (trails)
                world->sampleJediwindSaberTrail(actor.mRef, i, lit);

            Blade& blade = mBlades[{ actor.mRef, i }];
            blade.mSeen = true;
            blade.mSparkWait = std::max(0.f, blade.mSparkWait - duration);
            blade.mSoundWait = std::max(0.f, blade.mSoundWait - duration);
            if (!marks)
                continue;

            constexpr int mask = MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap
                | MWPhysics::CollisionType_Door;
            const MWPhysics::RayCastingResult hit
                = world->getRayCasting()->castRay(lit.mBase, lit.mTip, { actor }, {}, mask);
            if (!hit.mHit)
            {
                blade.mTouching = false;
                blade.mLastMark.reset();
                continue;
            }

            // Burn marks along the path the blade has burned since the last
            // one, each streak along that path so they join into a line. The
            // path is filled in only while the blade stays in one surface
            // (touching last frame too, facing the same way), and each mark
            // only where a short probe finds that surface under it, so no
            // mark hangs in the air between two things the blade touched.
            // A first mark lies along the blade.
            const bool sameSurface = blade.mTouching && blade.mLastMark && blade.mLastNormal * hit.mHitNormal > 0.9f
                && (*blade.mLastMark - hit.mHitPos).length() <= sMarkJoin;
            if (!sameSurface)
            {
                world->addJediwindSaberMark(hit.mHitPos, hit.mHitNormal, lit.mTip - lit.mBase, sMarkSize);
                blade.mLastMark = hit.mHitPos;
            }
            else
            {
                const osg::Vec3f path = hit.mHitPos - *blade.mLastMark;
                const int steps = std::min(sMaxMarksPerFrame, static_cast<int>(path.length() / sMarkSpacing));
                for (int step = 1; step <= steps; ++step)
                {
                    const osg::Vec3f where = *blade.mLastMark + path * (static_cast<float>(step) / steps);
                    const MWPhysics::RayCastingResult under = world->getRayCasting()->castRay(
                        where + hit.mHitNormal * sProbe, where - hit.mHitNormal * sProbe, { actor }, {}, mask);
                    if (under.mHit)
                        world->addJediwindSaberMark(under.mHitPos, under.mHitNormal, path, sMarkSize);
                }
                if (steps > 0)
                    blade.mLastMark = hit.mHitPos;
            }
            blade.mLastNormal = hit.mHitNormal;

            if (blade.mSparkWait <= 0.f)
            {
                spawn(sWallEffect, hit.mHitPos, hit.mHitNormal);
                blade.mSparkWait = sSparkInterval;
            }
            if (!blade.mTouching || blade.mSoundWait <= 0.f)
            {
                playJediwindSaberSound(actor, "saberhitwall", 3);
                blade.mSoundWait = sSoundInterval;
            }
            if (!blade.mTouching)
                Log(Debug::Verbose) << "Jediwind: blade of " << actor.getCellRef().getRefId().toDebugString()
                                    << " touches "
                                    << (hit.mHitObject.isEmpty() ? std::string("the ground")
                                                                 : hit.mHitObject.getCellRef().getRefId().toDebugString())
                                    << " at " << hit.mHitPos.x() << " " << hit.mHitPos.y() << " " << hit.mHitPos.z();
            blade.mTouching = true;
        }
    }

    void JediwindSaberContact::endFrame()
    {
        for (auto it = mBlades.begin(); it != mBlades.end();)
        {
            if (it->second.mSeen)
            {
                it->second.mSeen = false;
                ++it;
            }
            else
                it = mBlades.erase(it);
        }
    }
}
