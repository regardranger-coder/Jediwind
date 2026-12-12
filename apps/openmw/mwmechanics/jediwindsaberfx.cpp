#include "jediwindsaberfx.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/combat/bladeclash.hpp>
#include <components/jediwind/effects/bodymarks.hpp>
#include <components/jediwind/effects/clashflare.hpp>
#include <components/jediwind/effects/effectfile.hpp>
#include <components/jediwind/effects/effectinstance.hpp>
#include <components/jediwind/effects/effectloader.hpp>
#include <components/esm3/loadweap.hpp>
#include <components/jediwind/combat/saberstyle.hpp>
#include <components/jediwind/effects/gore.hpp>
#include <components/jediwind/saber/saberloader.hpp>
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
#include "../mwrender/camera.hpp"
#include "../mwworld/cellref.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/datetimemanager.hpp"
#include "../mwworld/inventorystore.hpp"

#include "actorutil.hpp"
#include "creaturestats.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace MWMechanics
{
    namespace
    {
        // Jedi Academy's effects for a blade meeting a blade or a shield, and the world. (A cut
        // has Jediwind's own, see burnBody: an .efx stays behind in the air as the body moves.)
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

        /// Jedi Academy's sound of flesh burning, for a saber's cuts.
        constexpr std::string_view sSizzleSound = "sound/player/fry.wav";
        /// A kill this long after the last cut is still that cut's (the damage is
        /// applied by Lua after the hit, at the end of the frame).
        constexpr double sKillAfterCut = 0.75;

        double simulationTime()
        {
            return MWBase::Environment::get().getWorld()->getTimeManager()->getSimulationTime();
        }

        void playSizzle(const MWWorld::Ptr& actor, float volume, float pitch = 1.f)
        {
            const std::string sound = Jediwind::Effects::findEffectSound(
                *MWBase::Environment::get().getResourceSystem()->getVFS(), sSizzleSound);
            if (!sound.empty())
                MWBase::Environment::get().getSoundManager()->playSound3D(
                    actor, VFS::Path::Normalized(sound), volume, pitch);
        }

        /// Where a cut at `where` meets the body itself: a blade's hit is found on the
        /// actor's collision cylinder, wider than the body, so it is brought in toward
        /// the body's middle, at the same height, to about the body's own width.
        osg::Vec3f onBody(const MWWorld::Ptr& victim, const osg::Vec3f& where)
        {
            const osg::Vec3f base = victim.getRefData().getPosition().asVec3();
            osg::Vec3f flat(where.x() - base.x(), where.y() - base.y(), 0.f);
            const float reach = victim.getClass().isNpc()
                ? 9.f
                : std::max(6.f, MWBase::Environment::get().getWorld()->getHalfExtents(victim).x() * 0.6f);
            const float distance = flat.length();
            if (distance > reach)
                flat *= reach / distance;
            return osg::Vec3f(base.x() + flat.x(), base.y() + flat.y(), where.z());
        }

        float roll(float low, float high)
        {
            auto& prng = MWBase::Environment::get().getWorld()->getPrng();
            return low + (high - low) * Misc::Rng::rollClosedProbability(prng);
        }

        /// The colour of the actor's blade; a warm white for a Morrowind weapon.
        osg::Vec3f bladeColour(const MWWorld::Ptr& actor)
        {
            if (const MWRender::Animation* animation = MWBase::Environment::get().getWorld()->getAnimation(actor))
            {
                const std::vector<Jediwind::Saber::LitBlade> lit = animation->getJediwindLitBlades();
                if (!lit.empty())
                    return osg::Vec3f(lit.front().mColor.r(), lit.front().mColor.g(), lit.front().mColor.b());
            }
            return osg::Vec3f(1.f, 0.9f, 0.7f);
        }

        /// Where the two fighters' blades are closest, if that is near `where`; otherwise `where`.
        osg::Vec3f betweenBlades(const MWWorld::Ptr& first, const MWWorld::Ptr& second, const osg::Vec3f& where)
        {
            constexpr float near = 60.f;
            const MWBase::World* world = MWBase::Environment::get().getWorld();
            const MWRender::Animation* a = world->getAnimation(first);
            const MWRender::Animation* b = world->getAnimation(second);
            if (a == nullptr || b == nullptr)
                return where;
            osg::Vec3f best = where;
            float closest = near;
            for (const Jediwind::Saber::LitBlade& one : a->getJediwindLitBlades())
                for (const Jediwind::Saber::LitBlade& other : b->getJediwindLitBlades())
                {
                    osg::Vec3f onOne;
                    osg::Vec3f onOther;
                    const float apart = Jediwind::Combat::segmentDistance(
                        { one.mBase, one.mTip }, { other.mBase, other.mTip }, &onOne, &onOther);
                    const osg::Vec3f middle = (onOne + onOther) * 0.5f;
                    if (apart < closest && (middle - where).length() < near)
                    {
                        closest = apart;
                        best = middle;
                    }
                }
            return best;
        }

        /// The flare over a clash, unless the world hides it from the camera or it is too far off.
        void spawnFlare(const osg::Vec3f& where, const osg::Vec3f& colour, float strength, float life,
            Jediwind::Effects::FlareKind kind)
        {
            MWBase::World* world = MWBase::Environment::get().getWorld();
            strength *= Settings::jediwind().mClashFlareStrength;
            const osg::Vec3f eye(world->getCamera()->getPosition());
            strength *= Jediwind::Effects::flareDistanceFade((where - eye).length());
            if (strength <= 0.01f)
                return;
            constexpr int mask = MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap
                | MWPhysics::CollisionType_Door;
            if (world->getRayCasting()->castRay(eye, where, mask).mHit)
                return;
            world->spawnJediwindFlare(where, colour, strength, life, kind);
        }

        const Jediwind::Effects::EffectFile& clashEffect()
        {
            // Jedi Academy's saber_clash.efx from the mounted archives (a mod archive's copy wins),
            // or the built-in flash and sparks when none is found.
            static const Jediwind::Effects::EffectFile effect = [] {
                const Jediwind::Effects::EffectFile* loaded = findJediwindEffect(Jediwind::Effects::sSaberClashEffect);
                return loaded != nullptr ? *loaded : Jediwind::Effects::builtinClashEffect();
            }();
            return effect;
        }

        /// Across a blade pointing along `axis`, round a body it meets facing `out`.
        osg::Vec3f sweepOf(const osg::Vec3f& axis, const osg::Vec3f& out)
        {
            osg::Vec3f along = axis ^ out;
            if (along.normalize() < 1e-3f)
                along = axis;
            return along;
        }

        /// What a lit blade does to the body it burns into: plasma bursts out of the
        /// cut where it meets the body as drawn, lighting what is around it, and a wound
        /// is left there that glows, sizzles and smokes. Returns the place on the body.
        osg::Vec3f burnBody(const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& out,
            const osg::Vec3f& along, const osg::Vec3f& colour)
        {
            using namespace Jediwind::Effects;
            MWBase::World* world = MWBase::Environment::get().getWorld();
            const bool wounds = Settings::jediwind().mSaberBodyMarks;
            MWRender::Animation* body = world->getAnimation(victim);
            std::optional<MWRender::Animation::JediwindCut> cut;
            if (body != nullptr)
                cut = body->cutJediwindBody(where, along, wounds);
            const osg::Vec3f at = cut ? cut->mPoint : onBody(victim, where);
            const osg::Vec3f normal = cut ? cut->mNormal : out;
            const CutSurface surface = cut ? cut->mSurface : CutSurface::Flesh;
            const bool armor = surface == CutSurface::Armor;
            Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId().toDebugString() << " is burned at "
                                << at.x() << " " << at.y() << " " << at.z() << " on "
                                << (armor                              ? "armour"
                                           : surface == CutSurface::Cloth ? "cloth"
                                                                          : "flesh")
                                << (!cut ? ", no surface found" : cut->mWound != nullptr ? ", wounded" : "") << ", "
                                << (at - where).length() << " from the contact";

            world->spawnJediwindEffect(saberCutPlasmaEffect(surface, colour), at + normal * 1.5f, normal);
            world->spawnJediwindEffect(saberCutSparksEffect(surface), at + normal * 2.f, sUp);
            const osg::Vec3f heat = armor ? osg::Vec3f(1.f, 0.86f, 0.66f) : osg::Vec3f(1.f, 0.6f, 0.28f);
            const osg::Vec3f light = heat * 0.75f + colour * 0.25f;
            world->spawnJediwindFlash(
                at + normal * 8.f, osg::Vec4f(light * (armor ? 2.6f : 2.f), 1.f), armor ? 240.f : 190.f, 0.2f);
            // The player's own eyes are spared: a flare on their own body would fill the view.
            if (body != nullptr && !body->isJediwindFirstPerson())
                spawnFlare(at + normal * 2.f, light, armor ? 0.8f : 0.62f, armor ? 0.24f : 0.2f, FlareKind::Burst);

            if (cut && cut->mWound != nullptr)
                world->getJediwindGore().addSmokingWound(
                    cut->mWound.get(), bodyMarkTiming(surface).mGlow * (armor ? 0.7f : 1.2f));
            if (wounds)
            {
                // The hiss of the cut, and a low, slow one under it as the wound cools.
                playSizzle(victim, 0.7f, 1.f);
                playSizzle(victim, 0.45f, 0.55f);
            }
            return at;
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

    namespace
    {
        bool isSingleBladedSaber(const MWWorld::ConstPtr& item)
        {
            if (item.getType() != ESM::Weapon::sRecordId)
                return false;
            const ESM::Weapon* weapon = item.get<ESM::Weapon>()->mBase;
            return Jediwind::Combat::isSingleBladeStyle(Jediwind::Combat::styleForWeaponType(weapon->mData.mType))
                && Jediwind::Saber::isSaberModel(weapon->mModel);
        }
    }

    MWWorld::Ptr jediwindOffhandSaber(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty() || !actor.getClass().isNpc() || !actor.getClass().hasInventoryStore(actor))
            return {};
        const ESM::RefId& chosen = actor.getClass().getCreatureStats(actor).getJediwindCombat().mOffhandSaber;
        if (chosen.empty())
            return {};
        MWWorld::InventoryStore& inv = actor.getClass().getInventoryStore(actor);
        const MWWorld::ContainerStoreIterator held = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
        if (held == inv.end() || !isSingleBladedSaber(*held))
            return {};
        if (inv.getSlot(MWWorld::InventoryStore::Slot_CarriedLeft) != inv.end())
            return {};
        MWWorld::Ptr other;
        for (MWWorld::ContainerStoreIterator it = inv.begin(MWWorld::ContainerStore::Type_Weapon); it != inv.end(); ++it)
        {
            if (it->getCellRef().getCount() <= 0 || !isSingleBladedSaber(*it))
                continue;
            // The saber in the weapon hand is not also in the other, unless the stack holds a second.
            if (it == held && it->getCellRef().getCount() < 2)
                continue;
            if (it->getCellRef().getRefId() == chosen)
                return *it;
            if (other.isEmpty())
                other = *it;
        }
        // The chosen saber has gone to the weapon hand (the two were swapped): the other one takes its place.
        return other;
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
            {
                // Across the blade, round the body: the way the cut runs.
                const std::vector<Jediwind::Saber::LitBlade> blades
                    = world->getAnimation(attacker)->getJediwindLitBlades();
                const osg::Vec3f swing = sweepOf(blades.front().mTip - blades.front().mBase, out);
                const osg::Vec3f burned = burnBody(victim, where, out, swing, bladeColour(attacker));
                playJediwindSaberSound(victim, "saberhit", 3);

                // Kept for saber gore, should this cut kill.
                JediwindCombatState& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
                const osg::Vec3f flesh = onBody(victim, where);
                for (int i = 0; i < 3; ++i)
                {
                    combat.mLastCutAt[i] = flesh[i];
                    combat.mLastCutOut[i] = out[i];
                    combat.mLastCutSwing[i] = swing[i];
                }
                combat.mLastCutTime = simulationTime();

                const JediwindGoreOptions& gore = jediwindGoreOptions();
                if (gore.mEnabled)
                {
                    // Every cut burns: a sizzle, and now and then a scrap thrown off.
                    world->getJediwindGore().addSizzle(burned, out, 1.f);
                    if (gore.mChunks > 0.f && roll(0.f, 1.f) < 0.5f * std::min(gore.mChunks, 2.f))
                        world->getJediwindGore().addChunks(burned, out, swing, 1, 0.6f);
                    if (!Settings::jediwind().mSaberBodyMarks) // otherwise the wound sizzles
                        playSizzle(victim, 0.6f);
                }
                break;
            }
            case JediwindBladeImpact::Blocked:
                spawn(sBlockEffect, where, out);
                playJediwindSaberSound(victim, "saberblock", 9);
                break;
            case JediwindBladeImpact::Parried:
                // The parry plays its own block sound.
                if (hasJediwindLitBlade(victim))
                    spawnJediwindClash(betweenBlades(attacker, victim, where), attacker, victim, 0.8f);
                else
                    spawn(sBlockEffect, where, out);
                break;
        }
    }

    void jediwindThrownSaberImpact(const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& path)
    {
        osg::Vec3f out = where - victim.getRefData().getPosition().asVec3();
        out.z() = 0.f;
        if (out.normalize() == 0.f)
            out = -path;
        // It spins flat, so the cut runs level round the body.
        burnBody(victim, where, out, sweepOf(sUp, out), osg::Vec3f(1.f, 0.9f, 0.7f));
        playJediwindSaberSound(victim, "saberhit", 3);
    }

    void jediwindBodyCut(
        const MWWorld::Ptr& attacker, const MWWorld::Ptr& body, const osg::Vec3f& where, const osg::Vec3f& middle)
    {
        if (!hasJediwindLitBlade(attacker))
            return;
        osg::Vec3f out = where - middle;
        if (out.normalize() == 0.f)
            out = sUp;
        const std::vector<Jediwind::Saber::LitBlade> blades
            = MWBase::Environment::get().getWorld()->getAnimation(attacker)->getJediwindLitBlades();
        burnBody(body, where, out, sweepOf(blades.front().mTip - blades.front().mBase, out), bladeColour(attacker));
        playJediwindSaberSound(body, "saberhit", 3);
    }

    void debugJediwindCut(const MWWorld::Ptr& victim)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const osg::Vec3f base = victim.getRefData().getPosition().asVec3();
        osg::Vec3f out = osg::Vec3f(world->getCamera()->getPosition()) - base;
        out.z() = 0.f;
        if (out.normalize() == 0.f)
            return;
        const osg::Vec3f across = out ^ sUp;
        out = out + across * roll(-0.9f, 0.9f);
        out.normalize();
        const osg::Vec3f half = world->getHalfExtents(victim);
        const osg::Vec3f where = base + out * half.x() + sUp * (half.z() * 2.f * roll(0.15f, 0.92f));
        const osg::Vec3f blade = sUp * roll(-1.f, 1.f) + across * roll(-1.f, 1.f);
        burnBody(victim, where, out, sweepOf(blade, out), osg::Vec3f(0.2f, 1.f, 0.3f));
    }

    void spawnJediwindClash(
        const osg::Vec3f& where, const MWWorld::Ptr& first, const MWWorld::Ptr& second, float strength)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const osg::Vec3f colourA = bladeColour(first);
        const osg::Vec3f colourB = bladeColour(second);
        world->spawnJediwindEffect(clashEffect(), where, sUp);
        world->spawnJediwindEffect(Jediwind::Effects::cinematicClashEffect(colourA, colourB, strength), where, sUp);
        const osg::Vec3f mix = (colourA + colourB) * 0.5f * 0.6f + osg::Vec3f(1.f, 0.95f, 0.85f) * 0.4f;
        world->spawnJediwindFlash(where, osg::Vec4f(mix * (2.5f * strength), 1.f), 260.f * strength, 0.22f);
        spawnFlare(where, mix, strength, 0.18f, Jediwind::Effects::FlareKind::Burst);
    }

    void spawnJediwindLockGlow(
        const osg::Vec3f& where, const MWWorld::Ptr& first, const MWWorld::Ptr& second, float interval)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const osg::Vec3f mix
            = (bladeColour(first) + bladeColour(second)) * 0.5f * 0.6f + osg::Vec3f(1.f, 0.95f, 0.85f) * 0.4f;
        world->spawnJediwindEffect(Jediwind::Effects::lockSparksEffect(mix), where, sUp);
        world->spawnJediwindFlash(where, osg::Vec4f(mix * 1.6f, 1.f), 240.f, interval * 3.f);
        spawnFlare(where, mix, roll(0.75f, 0.9f), interval * 2.f, Jediwind::Effects::FlareKind::Glow);
    }

    void playJediwindClashSound(const MWWorld::Ptr& actor)
    {
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        std::string name = Jediwind::Effects::pickSound(clashEffect(), Misc::Rng::rollProbability(prng));
        if (name.empty())
            name = "sound/weapons/saber/saberbounce" + std::to_string(1 + Misc::Rng::rollDice(3, prng)) + ".wav";
        const std::string sound
            = Jediwind::Effects::findEffectSound(*MWBase::Environment::get().getResourceSystem()->getVFS(), name);
        if (!sound.empty())
            MWBase::Environment::get().getSoundManager()->playSound3D(actor, VFS::Path::Normalized(sound), 1.f, 1.f);
    }

    JediwindGoreOptions& jediwindGoreOptions()
    {
        static JediwindGoreOptions options;
        return options;
    }

    void jediwindSaberKill(const MWWorld::Ptr& victim, const MWWorld::Ptr& attacker)
    {
        const JediwindGoreOptions& options = jediwindGoreOptions();
        if (!options.mEnabled || victim.isEmpty())
            return;
        JediwindCombatState& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
        const double cutTime = combat.mLastCutTime;
        combat.mLastCutTime = -1.0;
        if (cutTime < 0.0 || simulationTime() - cutTime > sKillAfterCut)
        {
            Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId() << " dies, not of a saber cut ("
                                << (cutTime < 0.0 ? -1.0 : simulationTime() - cutTime) << " s after one)";
            return;
        }
        const osg::Vec3f where(combat.mLastCutAt[0], combat.mLastCutAt[1], combat.mLastCutAt[2]);
        const osg::Vec3f out(combat.mLastCutOut[0], combat.mLastCutOut[1], combat.mLastCutOut[2]);
        const osg::Vec3f swing(combat.mLastCutSwing[0], combat.mLastCutSwing[1], combat.mLastCutSwing[2]);

        MWBase::World* world = MWBase::Environment::get().getWorld();
        Jediwind::Effects::GoreSystem& gore = world->getJediwindGore();
        const int chunks = static_cast<int>(std::lround(roll(6.f, 10.f) * std::max(options.mChunks, 0.f)));
        if (chunks > 0)
            gore.addChunks(where, out, swing, chunks, 1.f);
        gore.addSizzle(where, out, 2.5f);
        playSizzle(victim, 1.f);

        // By chance, the limb nearest the cut comes off, burned shut.
        Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId() << " dies of a saber cut at " << where.x() << " " << where.y() << " " << where.z()
                            << ", " << chunks << " chunks";
        // JEDIWIND_DISMEMBER_CHANCE overrides the setting for testing.
        static const char* const chanceOverride = std::getenv("JEDIWIND_DISMEMBER_CHANCE");
        const float chance = chanceOverride != nullptr ? std::strtof(chanceOverride, nullptr) : options.mDismemberChance;
        if (victim == getPlayer() || !victim.getClass().isNpc() || roll(0.f, 1.f) >= chance)
            return;
        MWRender::Animation* body = world->getAnimation(victim);
        if (body == nullptr)
            return;
        const Jediwind::Effects::GoreLimb limb = body->pickJediwindGoreLimb(where);
        if (limb == Jediwind::Effects::GoreLimb::None)
        {
            Log(Debug::Verbose) << "Jediwind: no limb near the cut on " << victim.getCellRef().getRefId();
            return;
        }
        std::optional<MWRender::Animation::JediwindSeveredLimb> severed = body->severJediwindLimb(limb);
        if (!severed)
        {
            Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId() << "'s "
                                << Jediwind::Effects::goreLimbInfo(limb).mName << " did not come off";
            return;
        }
        combat.mSeveredLimbs |= Jediwind::Effects::goreLimbBit(limb);
        // Off the way the blade went, out of the body and up.
        osg::Vec3f away = severed->mOut;
        away.z() = std::max(away.z(), 0.f);
        const osg::Vec3f velocity = out * roll(70.f, 140.f) + away * roll(20.f, 60.f) + swing * roll(40.f, 120.f)
            + osg::Vec3f(0.f, 0.f, roll(120.f, 220.f));
        const osg::Vec3f spin = osg::Vec3f(roll(-1.f, 1.f), roll(-1.f, 1.f), roll(-1.f, 1.f)) * roll(3.f, 9.f);
        gore.addLimb(severed->mPiece, severed->mJoint, -severed->mOut, severed->mOut, severed->mCapRadius, velocity,
            spin);
        gore.addSmokingCap(severed->mStump.get());
        Log(Debug::Verbose) << "Jediwind: " << victim.getCellRef().getRefId() << " loses its "
                            << Jediwind::Effects::goreLimbInfo(limb).mName;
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
