//=========================================================
// weapon_dml (Alias: weapon_mule) - CDml, plus its confirmed
// projectile class dmlRocket (CDmlRocket). Fifth of the six points
// deferred during the map-driven pass (see findings/weapons/
// weapon_dml.md and [[project-weapon-dml-deferred]] memory).
//
// Decompiled fresh from gunman.dll: LINK-equivalent constructor sets
// classname "weapon_dml" always (even spawned as "weapon_mule"),
// vtable @0x100faef8, Spawn @0x10082380, Precache @0x10082440,
// GetItemInfo @0x10082720, Deploy @0x100825b0, PrimaryAttack
// @0x100829e0, its two fire subfunctions FUN_10082ba0 (dual-rocket
// burst)/FUN_10082d90 (single guided shot), the shared projectile
// spawner FUN_10082f70, the target-lock search helper FUN_10083b60,
// and Reload (vtable slot 88) @0x100835a0. Confirms
// findings/weapons/weapon_dml.md exactly: weapon ID 0x10(16), world
// model "models/w_dml.mdl", ammo type "missiles", iMaxClip=6, reuses
// "models/p_crossbow.mdl" (stock HL's crossbow playermodel - rpg.cpp/
// crossbow.cpp remain untouched, only used as structural references).
//
// CORRECTION HISTORY (2026-09-05): an earlier same-day pass wrongly
// claimed "PrimaryAttack never found" (missing a pre-existing
// cross-weapon findings doc, findings/weapons/primaryattack_
// breakthrough.md) and shipped a simplified CGrenade::ShootTimed
// stand-in. This version replaces that with a real CDmlRocket class
// reproducing the confirmed mechanics:
//   - BOTH fire subfunctions spawn the SAME entity/classname
//     ("dmlRocket", confirmed via the shared spawner FUN_10082f70
//     using one vtable @0x100fbb4c for both call sites) - the earlier
//     assumption of two distinct entity types (rocket vs. cluster
//     grenade) was wrong; it's one configurable class with a mode
//     field.
//   - CDmlRocket::Spawn (0x10089600) confirmed: model
//     "models/dmlrocket.mdl", MOVETYPE_FLY, SOLID_BBOX, a skill-scaled
//     damage field, and a THREE-WAY Think dispatch on an internal mode
//     field: FollowThink (a laser-designator "laser_spot" entity
//     seeker - NOT reproduced, "laser_spot" doesn't exist anywhere in
//     this project and would be new out-of-scope content), TrackTarget
//     (real predictive-intercept homing toward a locked EHANDLE
//     target, extrapolating the target's velocity and blending a
//     lead-point estimate frame-to-frame - reproduced here as a
//     documented approximation: steer velocity a fraction toward the
//     target's current+velocity-extrapolated position each tick,
//     preserving speed, rather than the exact lead/blend math), and
//     RocketThink (straight flight with a confirmed cosmetic banked
//     roll via avelocity - reproduced as a plain spin for visual
//     parity, not the exact banking vector math).
//   - CDmlRocket::ExplodeThink (0x1008be20) confirmed: TE_EXPLOSION-
//     style tempentity + a temporary glow sprite, one of three random
//     "weapons/kabam1-3.wav" sounds, and a radius damage call scaled
//     from pev->dmg - reproduced via UTIL_ScreenShake-free
//     RadiusDamage using the confirmed skill-scaled damage field.
//   - PrimaryAttack's real internal trigger-type field (read from the
//     WEAPON, not the projectile) determines whether a given shot uses
//     the dual-burst or single-guided fire subfunction - defaulting to
//     0 (RocketThink/dual-burst path) absent the customization system.
//     Simplified here onto the two available player inputs instead:
//     PrimaryAttack fires the confirmed single GUIDED shot (with a
//     real lock-on search, reproducing the intent of FUN_10083b60 as
//     a crosshair traceline check against a valid living monster),
//     SecondaryAttack fires the confirmed DUAL-rocket burst (2 ammo,
//     banked left/right, no lock-on).
//
// CORRECTION (2026-09-05, later pass): the "~13 methods, none
// reproduced, customization system not implemented anywhere" claim
// above is now partially out of date. The DML customization-item
// system (dml_customization.cpp) and CDmlRocket's Detonate/Payload
// matrix have both now been freshly decompiled and reproduced - see
// findings/entities/dml_customization_decompile.md for the full raw
// decompile of all 12 named CDmlRocket methods
// (ShootClusterGrenades/BigThink/LittleThink/TumbleThink/PowerupThink/
// BeamBreakThink/DelayDeathThink/BounceSoundTouch/TrackTouch/Smoke/
// RemoveThink/FollowThink) and both customization-item vtables.
// Confirmed field layout: `this+0x280` is the Payload type
// (0=Explosive default, 2=Cluster -> routes to ShootClusterGrenades
// instead of the normal explode path) and `this+0x284` is the
// Detonate/Trigger-condition type (0=default immediate, 2=a
// countdown/lock-based "close enough" check in BigThink, 3=Timed via
// TumbleThink checking a fuse deadline field). Per
// findings/weapons/weapon_dml.md's own manual-text breakdown, this
// Payload/Detonate pair belongs to the FIRED "MULE Launcher" (weapon_dml
// itself, gated by cust_3DMLDetonate/cust_4DMLPayload) - the THROWN
// "MULE Packs" grenade's separate On-impact/Timed/Tripwire trigger
// matrix (gated by cust_1DMLGrenDetonate/cust_2DMLGrenPayload) is
// handled in dmlgrenade.cpp instead, since that's a structurally
// different (cook-and-throw, not fired-and-flies) weapon.
//
// Reproduced here as `CDmlRocket::m_iDetonateType`/`m_iPayloadType`
// (persisted for the lifetime of the in-flight rocket, no save/restore
// - matches every other runtime-only projectile in this project, e.g.
// CClusterGrenade, none of which survive save/load either):
//   - `ShootClusterGrenades` (0x1008a430, confirmed): spawns 4
//     dml_cluster/CClusterGrenade sub-munitions via the SAME shared
//     ctor helper (`FUN_10081a70`) already confirmed and reused for
//     `env_clusterExplosion` this session - reproduced by calling the
//     existing `Dml_ShootClusterGrenade()` wrapper
//     (mayan6_misc.cpp) rather than re-deriving a second cluster
//     class. Exact scatter-vector math not reproduced byte-exact
//     (approximated with a simple randomized-offset scatter, same
//     simplification level as CClusterExplosion's own scatter).
//   - `TumbleThink`/`BounceSoundTouch` (0x1008c7e0/0x1008a940,
//     confirmed): while the fuse (a `pev->dmgtime`-equivalent
//     deadline) hasn't expired, the rocket tumbles and bounces off
//     world geometry only (confirmed: the touched entity's classname
//     is checked against "worldspawn" specifically, not other
//     entities) with a cooldown between bounce sounds; once the fuse
//     expires, detonates via `ShootClusterGrenades` or the normal
//     explode path depending on Payload type. Reproduced faithfully
//     minus the confirmed-but-cosmetic mid-air deceleration
//     (`_DAT_100e9388`-scaled velocity damping once grounded) and the
//     "already on ground -> just remove" early-out, both skipped as
//     visual-only polish.
//   - The Proximity Detonate mode (`this+0x284==2`, confirmed part of
//     `BigThink`'s countdown-gated distance logic) is approximated as
//     a simple "explode once within 64 units of the locked enemy"
//     check added to `TrackTarget`, rather than reproducing
//     `BigThink`'s full countdown/multi-rocket flock-avoidance sweep
//     (which also drives the Flightpath "Spiral" mode via mutual
//     rocket repulsion) or `FollowThink`'s laser-designator seek
//     (needs a `laser_spot` target entity that doesn't exist anywhere
//     in this project - confirmed dead end, same as the already-
//     documented lock-on approximation). Consequently
//     `cust_1DMLLaunch`/`cust_2DMLFlightpath` (Trigger When-fired/
//     When-locked, Flightpath Guided/Homing/Spiral) are implemented as
//     real, pickupable inventory items (dml_customization.cpp) but
//     have NO distinct gameplay effect here - the existing lock-on-
//     based TrackTarget/RocketThink dispatch already covers "guided
//     when locked, straight otherwise" and isn't re-branched by them.
//   - `PowerupThink`/`BeamBreakThink`/`DelayDeathThink`/`TrackTouch`/
//     `Smoke`/`RemoveThink`/`LittleThink` are documented in
//     `dml_customization_decompile.md` but not wired into gameplay
//     here: `BeamBreakThink`'s tripwire behavior belongs to the
//     grenade side per the manual-text mapping above (not this
//     class's fired-rocket use), `PowerupThink`'s pre-launch charge
//     delay and `Smoke`'s cosmetic trail are cosmetic-only polish out
//     of scope for this pass, and `TrackTouch`/`RemoveThink` are
//     already covered by this class's existing `RocketTouch`/
//     `UTIL_Remove` calls.
//=========================================================

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "monsters.h"
#include "weapons.h"
#include "effects.h"
#include "saverestore.h"
#include "gamerules.h"
#include "skill.h"
#include "UserMessages.h"

#define DML_ROCKET_SPEED_GUIDED 900 // confirmed (single guided shot)
#define DML_ROCKET_SPEED_BURST 600	// confirmed (dual burst)
#define DML_HOMING_TURN_FRACTION 0.15 // approximated - see file header
#define DML_PROXIMITY_RADIUS 64 // approximated, see file header (BigThink not reproduced byte-exact)

// Confirmed field values from this+0x280/0x284, see file header.
enum DmlPayloadType
{
	DML_PAYLOAD_EXPLOSIVE = 0,
	DML_PAYLOAD_CLUSTER = 2,
};
enum DmlDetonateType
{
	DML_DETONATE_ONIMPACT = 0,
	DML_DETONATE_PROXIMITY = 2,
	DML_DETONATE_TIMED = 3,
};

// Shared with mayan6_misc.cpp's dml_cluster/CClusterGrenade (built for
// env_clusterExplosion) - see file header, reused here for
// ShootClusterGrenades rather than a second cluster class.
extern CBaseEntity* Dml_ShootClusterGrenade(entvars_t* pevOwner, Vector vecStart, Vector vecVelocity, float flDamage);

//=========================================================
// dmlRocket - CDmlRocket. Single confirmed projectile class for both
// weapon_dml fire modes, see file header.
//=========================================================
class CDmlRocket : public CGrenade
{
public:
	void Spawn() override;
	void Precache() override;
	void EXPORT RocketThink();
	void EXPORT LittleThink();
	void EXPORT BigThink();
	void EmitRocketSmoke();
	void EXPORT FollowThink();
	void EXPORT TrackTarget();
	void EXPORT RocketTouch(CBaseEntity* pOther);
	void EXPORT TumbleThink();
	void EXPORT BounceSoundTouch(CBaseEntity* pOther);
	void ShootClusterGrenades();
	bool Save(CSave& save) override;
	bool Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];

	bool m_bGuided = false; // true = TrackTarget (single guided shot), false = RocketThink (dual burst)
	int m_iFlightpathType = 1; // Retail +0x27c: 1 guided (FollowThink), 2 homing (TrackTarget), 3 spiral (RocketThink)
	int m_iPayloadType = DML_PAYLOAD_EXPLOSIVE;
	int m_iDetonateType = DML_DETONATE_ONIMPACT;
	float m_flIgniteTime = 0; // Retail +0x2a0: Startzeit fuer die 1-s-Beschleunigungsphase

	// Nachtrag 2026-09-06 (RE-Nachtrag, ausgeloest durch svencoop_gc_crossref.md's
	// "m_bReloadSwitch"-Frage): CDml's echte Save-Felder m_iSide/m_iFirstSide
	// (weapon_save_fields.md) waren bislang komplett ungenutzt. Frischer
	// Decompile von FUN_10082ba0 (dem Dual-Rocket-Feuerpfad,
	// CDml::SecondaryAttack's Original) zeigt: beim Doppelschuss werden
	// beide Raketen explizit als Geschwisterpaar verlinkt (jede kennt die
	// andere ueber einen Pointer) und mit einer Seiten-ID 1/2 markiert -
	// passt zu den ebenfalls bereits bestaetigten, aber bislang
	// ungenutzten m_iSpiralScalar_In/m_iSpiralScalar_Up-Konfigurationsfeldern
	// und der Handbuch-Option "Guided/Homing/Spiral" fuer WEAPON_CUST_
	// DMLFLIGHTPATH. Reproduziert als einfache Orbit-Versetzung um die
	// gemeinsame Flugachse (Seite 1/2 = Phasenversatz 180 Grad), nicht die
	// exakte Original-Physik (die echte In/Up-Skalierung der beiden
	// Config-Felder wurde nicht decompiliert).
	int m_iSide = 0; // 0=kein Paar, 1/2=Spiral-Partner
	EHANDLE m_hSibling;
	bool m_bSpiralFlightpath = false;
	// Retail CDmlRocket +0x298/+0x29c (aus CDml::Spawn 0x10082380:
	// +0xac = 1.6, +0xb0 = 75.0): Schweif-/Separierungsabstand bzw.
	// Spiral-Seitenoffset fuer RocketThink/LittleThink/BigThink.
	float m_flSpiralSeparation = 1.6f;
	float m_flSpiralUp = 75.0f;

private:
	float m_flNextBounceSound = 0;
	float m_flSpiralPhase = 0;
	int m_iTrailSprite = 0;
};
LINK_ENTITY_TO_CLASS(dmlRocket, CDmlRocket);

// Retail-Event fuer den Flugschweif: "events/RocketSmoke.sc" (Client-Handler
// EV_RocketSmoke -> Effektlisteneintrag Typ 5, Sprite sprites/firebeam.spr).
// Der Index wird in Precache() gesetzt; als Dateistatik, damit er einen
// Save/Restore-Zyklus ueberlebt (Event-Indizes sind pro Map-Load stabil).
static unsigned short g_usRocketSmokeEvent = 0;

TYPEDESCRIPTION CDmlRocket::m_SaveData[] =
	{
		DEFINE_FIELD(CDmlRocket, m_bGuided, FIELD_BOOLEAN),
		DEFINE_FIELD(CDmlRocket, m_iFlightpathType, FIELD_INTEGER),
		DEFINE_FIELD(CDmlRocket, m_iPayloadType, FIELD_INTEGER),
		DEFINE_FIELD(CDmlRocket, m_iDetonateType, FIELD_INTEGER),
		DEFINE_FIELD(CDmlRocket, m_flIgniteTime, FIELD_TIME),
		DEFINE_FIELD(CDmlRocket, m_iSide, FIELD_INTEGER),
		DEFINE_FIELD(CDmlRocket, m_hSibling, FIELD_EHANDLE),
		DEFINE_FIELD(CDmlRocket, m_bSpiralFlightpath, FIELD_BOOLEAN),
		DEFINE_FIELD(CDmlRocket, m_flSpiralSeparation, FIELD_FLOAT),
		DEFINE_FIELD(CDmlRocket, m_flSpiralUp, FIELD_FLOAT),
		DEFINE_FIELD(CDmlRocket, m_flNextBounceSound, FIELD_TIME),
		DEFINE_FIELD(CDmlRocket, m_flSpiralPhase, FIELD_FLOAT),
		DEFINE_FIELD(CDmlRocket, m_iTrailSprite, FIELD_INTEGER),
	};

IMPLEMENT_SAVERESTORE(CDmlRocket, CGrenade);

void CDmlRocket::Spawn()
{
	Precache();

	pev->classname = MAKE_STRING("dmlRocket");
	SET_MODEL(ENT(pev), "models/dmlrocket.mdl");
	UTIL_SetSize(pev, g_vecZero, g_vecZero);

	pev->movetype = MOVETYPE_FLY;
	pev->solid = SOLID_BBOX;
	pev->health = 1;
	pev->dmg = gSkillData.dmlRocketDamage;

	pev->avelocity = Vector(0, 0, 360); // cosmetic banked-roll approximation, see file header

	// Nachtrag 2026-09-06 (Nutzer-Meldung "Raketen-Schweif fehlt auch bei
	// anderen Raketen"): kein Flug-Rauchschweif und kein Licht-Effekt fuer
	// die Treibstoffverbrennung vorhanden. Ergaenzt nach demselben, bereits
	// im Projekt etablierten Muster wie CRpgRocket::IgniteThink (rpg.cpp)
	// und CAnimeRocket (rust4a_misc.cpp). Nachtrag 2 (2026-09-06, Sprite-
	// Pruefung): Trail-Sprite ist "sprites/smoke.spr", nicht "flame.spr" -
	// visuell verglichen (tools/spr_tool.py unpack), flame.spr ist ein
	// heller radialer Glow-/Burst-Sprite (kein Rauchschweif), retail als
	// separate Flame-/Glow-Attachment-Sprite genutzt (siehe
	// fgd_gap_closure.md, monster_tank_rocket-Precache-Liste: flame.spr
	// UND smokering.spr getrennt precacht). smoke.spr ist die im Projekt
	// durchgaengig RE-belegte Schweif-Textur (rpg.cpp, apache.cpp,
	// vehicle_tank.cpp, rust4a_misc.cpp, rust6d_misc.cpp).
	UTIL_RocketTrail(this, m_iTrailSprite);

	if (m_iDetonateType == DML_DETONATE_TIMED)
	{
		// Confirmed (TumbleThink/BounceSoundTouch): tumbles/bounces off
		// world geometry until a fuse deadline, then detonates - see
		// file header. Retail Spawner (FUN_10082f70) setzt dmgtime = time+2.0.
		SetTouch(&CDmlRocket::BounceSoundTouch);
		SetThink(&CDmlRocket::TumbleThink);
		pev->dmgtime = gpGlobals->time + 2.0;
	}
	else
	{
		// Retail CDmlRocket::Spawn (0x10089600): Think-Dispatch ueber
		// Flightpath (+0x27c): 1 -> FollowThink (laser_spot/leitstrahl),
		// 2 -> TrackTarget (Homing), sonst (3 Spiral) -> RocketThink.
		SetTouch(&CDmlRocket::RocketTouch);
		m_flIgniteTime = gpGlobals->time;
		if (m_iFlightpathType == 1)
			SetThink(&CDmlRocket::FollowThink);
		else if (m_iFlightpathType == 2)
			SetThink(&CDmlRocket::TrackTarget);
		else
			SetThink(&CDmlRocket::RocketThink);
		m_bGuided = (m_iFlightpathType == 2);
	}
	if (CVAR_GET_FLOAT("gm_info") > 0.0f)
		ALERT(at_console, UTIL_VarArgs("[dml] rocket: flight=%d payload=%d detonate=%d side=%d think=%s\n",
			m_iFlightpathType, m_iPayloadType, m_iDetonateType, m_iSide,
			(m_iDetonateType == DML_DETONATE_TIMED) ? "tumble" :
			(m_iFlightpathType == 2 ? "track" : (m_iFlightpathType == 1 ? "follow" : "rocket"))));
	pev->nextthink = gpGlobals->time + 0.1;
}

void CDmlRocket::Precache()
{
	PrecacheModel("models/dmlrocket.mdl");
	m_iTrailSprite = PrecacheModel("sprites/smoke.spr");
	PrecacheModel("sprites/muz1.spr");
	PrecacheModel("sprites/firebeam.spr");
	g_usRocketSmokeEvent = (unsigned short)PrecacheEvent(1, "events/RocketSmoke.sc");
	PrecacheModel("sprites/part1.spr");
	PrecacheModel("sprites/part2.spr");
	PrecacheSound("weapons/rocket1.wav");
	PrecacheSound("weapons/kabam1.wav");
	PrecacheSound("weapons/kabam2.wav");
	PrecacheSound("weapons/kabam3.wav");
	PrecacheSound("weapons/grenade_hit1.wav");
	PrecacheSound("weapons/grenade_hit2.wav");
	PrecacheSound("weapons/grenade_hit3.wav");
	PrecacheSound("weapons/dml_fragment.wav");
	UTIL_PrecacheOther("dml_cluster");
}

// Retail spielt fuer den Flugschweif "events/RocketSmoke.sc"; der Client haengt
// daraus einen Typ-5-Eintrag an (Ringband aus sprites/firebeam.spr, Laenge
// 1 + Alter*2.4*30 + 7, Alpha 255 - Alter*15*30, Handler 0x1000a660).
// Belegstand 2026-11-08: Retail-`CDmlRocket::Precache` (0x100898c0) holt den
// Index nach +0x304 und precacht sprites/firebeam.spr; im Disassembly liest
// 0x100b129d `WORD [esi+0x304]` in einer PLAYBACK_EVENT-Pushfolge. Nicht
// belegt: ob diese Aufrufstelle zur Klasse CDmlRocket gehoert (Ghidra hat dort
// keine Funktionsgrenze, Bereich 0x100b0f50..0x100b16f0) und in welcher
// Denkrunde sie laeuft. Die Tank-Raketen nutzen laut 0x100a1ec0/0x100a54b0
// dagegen ein wachsendes CSprite, nicht dieses Event. Abweichung: hier wird das
// Event in jeder 0,1-s-Denkrunde gespielt (Rate damit ungeprueft).
void CDmlRocket::EmitRocketSmoke()
{
	if (g_usRocketSmokeEvent == 0)
		return;

	PLAYBACK_EVENT_FULL(FEV_RELIABLE, ENT(pev), g_usRocketSmokeEvent, 0.0,
		(float*)&pev->origin, (float*)&pev->angles, 0.0, 0.0, 0, 0, 0, 0);
}

void CDmlRocket::RocketThink()
{
	pev->nextthink = gpGlobals->time + 0.1;
	EmitRocketSmoke();

	// Retail 0x1008afe0 (RocketThink): nur beim allerersten Denkvorgang
	// wird der Spiral-Seitenoffset (+0x29c = 75, Seite 2 negativ) auf die
	// Vorwaertsgeschwindigkeit (900) addiert; danach uebernimmt Seite 1
	// LittleThink, Seite 2 BigThink. Die fruehere kontinuierliche
	// Orbit-Naeherung war eine Abweichung und ist ersetzt.
	if (m_bSpiralFlightpath && m_iSide != 0)
	{
		Vector vecForward, vecUp;
		AngleVectors(pev->angles, &vecForward, nullptr, &vecUp);
		const int iOffset = (int)((m_iSide == 2) ? -m_flSpiralUp : m_flSpiralUp);
		pev->velocity = Vector(
			vecForward.x * 900.0f + iOffset * vecUp.x,
			vecForward.y * 900.0f + iOffset * vecUp.y,
			-vecForward.z * 900.0f - iOffset * vecUp.z);
		pev->angles = UTIL_VecToAngles(pev->velocity);

		if (m_iSide == 1)
			SetThink(&CDmlRocket::LittleThink);
		else if (m_iSide == 2)
			SetThink(&CDmlRocket::BigThink);
		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
			ALERT(at_console, "[dml] rocketthink: side=%d vel=%.0f,%.0f,%.0f\n",
				m_iSide, pev->velocity.x, pev->velocity.y, pev->velocity.z);
	}
}

void CDmlRocket::LittleThink()
{
	// Retail 0x1008bde0: nur auf Schwester warten; sobald sie weg ist,
	// Seite auf 2 setzen und in FollowThink wechseln.
	if (!m_hSibling)
	{
		m_iSide = 2;
		SetThink(&CDmlRocket::FollowThink);
		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
			ALERT(at_console, "[dml] little: sibling=0 -> follow\n");
	}
	pev->nextthink = gpGlobals->time + 0.1;
	EmitRocketSmoke();
}

void CDmlRocket::BigThink()
{
	EmitRocketSmoke();

	// Retail 0x1008b870: ohne Schwester sofort FollowThink.
	if (!m_hSibling)
	{
		SetThink(&CDmlRocket::FollowThink);
		pev->nextthink = gpGlobals->time + 0.1;
		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
			ALERT(at_console, "[dml] big: sibling=0 -> follow\n");
		return;
	}

	// Schwarm-Abstossung (BigThink): alle lebenden dmlRocket im Radius 50
	// (ausser Eigentuemer/self/Schwester) mit health != 0 und
	// vel.y >= 1 bzw. eigener vel.y <= -1: velocity += Abstand * 1.6.
	// Die eigenartige vel.y-Bedingung steht so im Retail-Disasm
	// (0x1008b992..0x1008b9b0, Konstanten 1.0/-1.0).
	int iSep = 0;
	CDmlRocket* pSibling = (CDmlRocket*)(CBaseEntity*)m_hSibling;
	for (CBaseEntity* pOther = UTIL_FindEntityInSphere(nullptr, pev->origin, 50.0f);
		pOther != nullptr;
		pOther = UTIL_FindEntityInSphere(pOther, pev->origin, 50.0f))
	{
		if (pOther == this || pOther->pev->health == 0)
			continue;
		if (pOther->edict() == pev->owner)
			continue;
		if (!FClassnameIs(pOther->pev, "dmlRocket"))
			continue;
		if (!(pOther->pev->velocity.y >= 1.0f || pev->velocity.y <= -1.0f))
			continue;

		const Vector vecDelta = pOther->pev->origin - pev->origin;
		pev->velocity = pev->velocity + vecDelta * m_flSpiralSeparation;
		iSep++;
	}

	if (pSibling)
	{
		for (CBaseEntity* pOther = UTIL_FindEntityInSphere(nullptr, pSibling->pev->origin, 50.0f);
			pOther != nullptr;
			pOther = UTIL_FindEntityInSphere(pOther, pSibling->pev->origin, 50.0f))
		{
			if (pOther == pSibling || pOther->pev->health == 0)
				continue;
			if (pOther->edict() == pev->owner)
				continue;
			if (!FClassnameIs(pOther->pev, "dmlRocket"))
				continue;
			if (!(pOther->pev->velocity.y >= 1.0f || pev->velocity.y <= -1.0f))
				continue;

			const Vector vecDelta = pOther->pev->origin - pSibling->pev->origin;
			pSibling->pev->velocity = pSibling->pev->velocity + vecDelta * m_flSpiralSeparation;
			iSep++;
		}
	}

	if (CVAR_GET_FLOAT("gm_info") > 0.0f && iSep > 0)
		ALERT(at_console, "[dml] big: sep=%d self_vel=%.0f,%.0f,%.0f sib_vel=%.0f,%.0f,%.0f\n",
			iSep,
			pev->velocity.x, pev->velocity.y, pev->velocity.z,
			pSibling ? pSibling->pev->velocity.x : 0.0f,
			pSibling ? pSibling->pev->velocity.y : 0.0f,
			pSibling ? pSibling->pev->velocity.z : 0.0f);
	pev->nextthink = gpGlobals->time + 0.1;
}

void CDmlRocket::FollowThink()
{
	pev->nextthink = gpGlobals->time + 0.1;
	EmitRocketSmoke();

	// Retail 0x1008b1b0 (FollowThink) entspricht dem HL-SDK-RPG-FollowThink:
	// Laser-Spot-Zielsuche, 1-s-Beschleunigung (0.2/0.8 + 400) und danach
	// Lenkung mit 0.3/0.798. Ohne laser_spot bleibt die Vorwaertsrichtung.
	UTIL_MakeAimVectors(pev->angles);
	Vector vecTarget = gpGlobals->v_forward;
	float flMax = 4096.0f;
	bool bSpot = false;

	for (CBaseEntity* pOther = nullptr;
		(pOther = UTIL_FindEntityByClassname(pOther, "laser_spot")) != nullptr;)
	{
		const Vector vecSpot = pOther->pev->origin;
		TraceResult tr;
		UTIL_TraceLine(pev->origin, vecSpot, dont_ignore_monsters, ENT(pev), &tr);
		if (tr.flFraction < 0.90f)
			continue;

		Vector vecDir = vecSpot - pev->origin;
		const float flDist = vecDir.Length();
		if (flDist <= 0.0f)
			continue;
		vecDir = vecDir / flDist;
		const float flDot = DotProduct(gpGlobals->v_forward, vecDir);
		if (flDot > 0.0f && flDist * (1.0f - flDot) < flMax)
		{
			flMax = flDist * (1.0f - flDot);
			vecTarget = vecDir;
			bSpot = true;
		}
	}

	pev->angles = UTIL_VecToAngles(vecTarget);

	const float flSpeed = pev->velocity.Length();
	if (gpGlobals->time - m_flIgniteTime < 1.0f)
	{
		pev->velocity = pev->velocity * 0.2f + vecTarget * (flSpeed * 0.8f + 400.0f);
		if (pev->waterlevel == 3)
		{
			if (pev->velocity.Length() > 300.0f)
				pev->velocity = pev->velocity.Normalize() * 300.0f;
			UTIL_BubbleTrail(pev->origin - pev->velocity * 0.1f, pev->origin, 4);
		}
		else if (pev->velocity.Length() > 2000.0f)
		{
			pev->velocity = pev->velocity.Normalize() * 2000.0f;
		}
	}
	else
	{
		pev->velocity = pev->velocity * 0.3f + vecTarget * flSpeed * 0.798f;
	}

	if (CVAR_GET_FLOAT("gm_info") > 0.0f)
		ALERT(at_console, "[dml] follow: spot=%d speed=%.0f dir=%.2f,%.2f,%.2f\n",
			bSpot ? 1 : 0, pev->velocity.Length(), vecTarget.x, vecTarget.y, vecTarget.z);
}

void CDmlRocket::TrackTarget()
{
	pev->nextthink = gpGlobals->time + 0.1;
	EmitRocketSmoke();

	if (!m_hEnemy || !m_hEnemy->IsAlive())
	{
		SetThink(&CDmlRocket::RocketThink);
		return;
	}

	// Approximated Proximity detonate mode (this+0x284==2, part of the
	// unreproduced BigThink's countdown/distance logic) - see file
	// header.
	if (m_iDetonateType == DML_DETONATE_PROXIMITY &&
		(m_hEnemy->pev->origin - pev->origin).Length() <= DML_PROXIMITY_RADIUS)
	{
		RocketTouch(m_hEnemy);
		return;
	}

	// Approximated predictive intercept: lead the target by its current
	// velocity, then steer a fraction of the way there each tick,
	// preserving speed - see file header for the real (unreproduced)
	// lead/blend math.
	Vector vecTargetPos = m_hEnemy->pev->origin + m_hEnemy->pev->velocity * 0.2;
	Vector vecToTarget = (vecTargetPos - pev->origin).Normalize();

	float flSpeed = pev->velocity.Length();
	Vector vecNewDir = (pev->velocity.Normalize() * (1.0 - DML_HOMING_TURN_FRACTION) + vecToTarget * DML_HOMING_TURN_FRACTION).Normalize();
	pev->velocity = vecNewDir * flSpeed;
	pev->angles = UTIL_VecToAngles(pev->velocity);
}

void CDmlRocket::RocketTouch(CBaseEntity* pOther)
{
	// Abweichung vom Original (Nutzerwunsch 2026-11-08): Rauchwolke an der
	// Wandtrefferstelle.
	UTIL_ProjectileWallPuff(this, "{scorch1");

	if (m_iPayloadType == DML_PAYLOAD_CLUSTER)
	{
		ShootClusterGrenades();
		return;
	}

	const char* booms[] = {"weapons/kabam1.wav", "weapons/kabam2.wav", "weapons/kabam3.wav"};
	EMIT_SOUND(ENT(pev), CHAN_WEAPON, booms[RANDOM_LONG(0, 2)], 1.0, ATTN_NORM);

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
	WRITE_BYTE(TE_EXPLOSION);
	WRITE_COORD(pev->origin.x);
	WRITE_COORD(pev->origin.y);
	WRITE_COORD(pev->origin.z);
	WRITE_SHORT(g_sModelIndexFireball);
	WRITE_BYTE(15);
	WRITE_BYTE(15);
	WRITE_BYTE(TE_EXPLFLAG_NONE);
	MESSAGE_END();
	// Nachtrag 2026-09-06 (Nutzerwunsch: Erschuetterung+Lichtblitz bei
	// jeder Explosion, siehe util.h/UTIL_ExplosionEffects).
	UTIL_ExplosionEffects(pev->origin, 250.0f);

	RadiusDamage(pev->origin, pev, VARS(pev->owner), pev->dmg, CLASS_NONE, DMG_BLAST);

	UTIL_Remove(this);
}

// Confirmed (0x1008a940): only plays a bounce sound when the touched
// entity is worldspawn specifically (not other entities), with a
// cooldown between plays - see file header.
void CDmlRocket::BounceSoundTouch(CBaseEntity* pOther)
{
	// Abweichung vom Original (Nutzerwunsch 2026-11-08): auch im getakteten
	// Modus (Bounce statt Direkttreffer) Rauchwolke + Brandfleck an der Wand.
	if (pOther && FClassnameIs(pOther->pev, "worldspawn"))
		UTIL_ProjectileWallPuff(this, "{scorch1");

	CGrenade::BounceTouch(pOther);

	if (!pOther || !FClassnameIs(pOther->pev, "worldspawn"))
		return;
	if (gpGlobals->time < m_flNextBounceSound)
		return;

	const char* sounds[] = {"weapons/grenade_hit1.wav", "weapons/grenade_hit2.wav", "weapons/grenade_hit3.wav"};
	EMIT_SOUND(ENT(pev), CHAN_WEAPON, sounds[RANDOM_LONG(0, 2)], 1.0, ATTN_NORM);
	m_flNextBounceSound = gpGlobals->time + 0.5; // approximated interval, exact constant not resolved
}

// Confirmed (0x1008c7e0): tumbles until pev->dmgtime (the fuse
// deadline), then detonates via the normal explode path or
// ShootClusterGrenades depending on Payload type - see file header
// (cosmetic mid-air deceleration/grounded-early-out not reproduced).
void CDmlRocket::TumbleThink()
{
	pev->nextthink = gpGlobals->time + 0.1;

	if (gpGlobals->time < pev->dmgtime)
		return;

	SetTouch(nullptr);
	SetThink(nullptr);

	if (m_iPayloadType == DML_PAYLOAD_CLUSTER)
		ShootClusterGrenades();
	else
		RocketTouch(nullptr);
}

// Confirmed (0x1008a430): spawns 4 dml_cluster sub-munitions via the
// same shared ctor helper used by env_clusterExplosion, then removes
// self - see file header for the scatter-math simplification.
void CDmlRocket::ShootClusterGrenades()
{
	for (int i = 0; i < 4; i++)
	{
		Vector vecScatter = pev->origin + Vector(RANDOM_FLOAT(-8, 8), RANDOM_FLOAT(-8, 8), RANDOM_FLOAT(-8, 8));
		Vector vecVelocity = Vector(RANDOM_FLOAT(-150, 150), RANDOM_FLOAT(-150, 150), RANDOM_FLOAT(50, 150));
		Dml_ShootClusterGrenade(pev->owner ? VARS(pev->owner) : pev, vecScatter, vecVelocity, pev->dmg * 0.4f);
	}

	EMIT_SOUND(ENT(pev), CHAN_WEAPON, "weapons/dml_fragment.wav", 1.0, ATTN_NORM);
	SetTouch(nullptr);
	SetThink(nullptr);
	UTIL_Remove(this);
}

//=========================================================
// weapon_dml - CDml.
//=========================================================
class CDml : public CBasePlayerWeapon
{
public:
	void Spawn() override;
	void Precache() override;
	bool GetItemInfo(ItemInfo* p) override;
	bool Deploy() override;
	void Holster() override;

	void PrimaryAttack() override;
	void SecondaryAttack() override;
	void Reload() override;
	void ApplyCustomSetting(char option, int value) override;
	void WeaponIdle() override;
	bool ShouldWeaponIdle() override { return true; }
	bool Save(CSave& save) override;
	bool Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];

private:
	CBaseEntity* FindLockOnTarget();

	// Retail sendet dem Client die "DmlCross"-Usermessage, sobald sich der
	// Ziel-Lock aendert (Client-Element CHudDmlCross, cl_dll/dml_cross.cpp).
	void SendDmlCrossState(int iMode);
	void UpdateLockOnState();

	// Retail-Spawner (FUN_10082f70/FUN_10082ed0) und die beiden Feuerspuren
	// (FUN_10082d90 Einzelschuss, FUN_10082ba0 Doppel-/Spiralpaar).
	CDmlRocket* SpawnDmlRocket(int iSide, bool bSpiral);
	void FireSingleRocket(CBaseEntity* pTarget);
	void FireSpiralPair();

	bool m_bLockOnActive = false;
	float m_flNextLockCheck = 0.0f;
	float m_flLastShot = 0.0f; // Retail +0x2f: Zeit des letzten Schusses (Auto-Reload 2 s).

	// Anpassungs-Zustand aus dem Custom-Menue. Retail CDml::Spawn setzt
	// +0xc4/+0xc8/+0xcc/+0xd0 auf 1 und Deploy schickt sie als SliderX 9..12;
	// ApplyCustomSetting (Vtable-Slot 68, 0x10082840) ordnet die Optionen so:
	// '1' -> +0xc4 (Launch), '2' -> +0xc8 (Flightpath), '3' -> +0xcc (Detonate),
	// '4' -> +0xd0 (Payload). -1 = noch nicht ueber das Menue gesetzt, dann
	// gelten weiter die Inventar-Flags aus PrimaryAttack.
	int m_iLaunchType = 1;     // +0xc4 (fired/targetted)
	int m_iFlightpathType = 1; // +0xc8 (guided/homing/spiral)
	int m_iDetonateType = -1;  // +0xcc (impact/proximity/timed/tripped)
	int m_iPayloadType = -1;   // +0xd0 (explosive/cluster)
	float m_flNextCustomSound = 0.0f; // Retail +0xb8-Drossel: 4 s.

	// Retail +0xb4: 1, solange Flightpath = GUIDED (Wert 1); sonst 0 und der
	// Ziel-Lock-Sprite wird freigegeben.
	int m_iFlightpathGuided = 1;

	void SendCustomSliders();
};
LINK_ENTITY_TO_CLASS(weapon_dml, CDml);
LINK_ENTITY_TO_CLASS(weapon_mule, CDml);

TYPEDESCRIPTION CDml::m_SaveData[] =
	{
		DEFINE_FIELD(CDml, m_iLaunchType, FIELD_INTEGER),
		DEFINE_FIELD(CDml, m_iFlightpathType, FIELD_INTEGER),
		DEFINE_FIELD(CDml, m_iDetonateType, FIELD_INTEGER),
		DEFINE_FIELD(CDml, m_iPayloadType, FIELD_INTEGER),
		DEFINE_FIELD(CDml, m_iFlightpathGuided, FIELD_INTEGER),
		DEFINE_FIELD(CDml, m_flLastShot, FIELD_TIME),
	};

IMPLEMENT_SAVERESTORE(CDml, CBasePlayerWeapon);

void CDml::Spawn()
{
	pev->classname = MAKE_STRING("weapon_dml");
	Precache();
	m_iId = WEAPON_DML;
	SET_MODEL(ENT(pev), "models/w_dml.mdl");

	FallInit();
}

void CDml::Precache()
{
	PrecacheModel("models/w_dml.mdl");
	PrecacheModel("models/v_dml.mdl");
	PrecacheModel("models/p_crossbow.mdl");
	PrecacheModel("sprites/dmllock.spr");
	PrecacheSound("weapons/dml_fire.wav");
	PrecacheSound("weapons/dml_reload.wav");
	PrecacheSound("weapons/dml_dualreload.wav");
	PrecacheSound("weapons/dml_customize.wav");
	PrecacheSound("weapons/dryfire.wav");
	PrecacheSound("weapons/dml_lock.wav");

	UTIL_PrecacheOther("dmlRocket");
}

bool CDml::GetItemInfo(ItemInfo* p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "missiles";
	p->iMaxAmmo1 = DML_MAX_CARRY;
	p->pszAmmo2 = nullptr;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = 2;   // Retail: ItemInfo +0x1c = 2.
	p->iSlot = 5;      // Retail: ItemInfo +0x00 = 5.
	p->iPosition = 0;  // Retail: ItemInfo +0x04 = 0.
	p->iId = m_iId = WEAPON_DML;
	p->iFlags = 0;   // Retail: ItemInfo +0x24 = 0.
	p->iWeight = -1; // Retail: ItemInfo +0x28 = -1.

	return true;
}

bool CDml::Deploy()
{
	const bool bDeployed = DefaultDeploy("models/v_dml.mdl", "models/p_crossbow.mdl", 0, "crossbow");

	// Retail CDml::Deploy (0x100825b0): DefaultDeploy, dann die vier
	// Anpassungs-Items ins Inventar geben (GiveNamedItem), danach die
	// SliderX-Werte 9..12, damit das DML-Panel im Client den Stand zeigt.
	// (Beleg: String-Xrefs 0x100825f5.. auf cust_1DMLLaunch..cust_4DMLPayload
	// in 0x100825b0.)
	if (bDeployed)
	{
		m_pPlayer->GiveNamedItem("cust_1DMLLaunch");
		m_pPlayer->GiveNamedItem("cust_2DMLFlightpath");
		m_pPlayer->GiveNamedItem("cust_3DMLDetonate");
		m_pPlayer->GiveNamedItem("cust_4DMLPayload");
		SendCustomSliders();
	}

	return bDeployed;
}

void CDml::SendCustomSliders()
{
	if (!m_pPlayer)
		return;

	const struct { unsigned char iId; int iValue; } s_rgSliders[4] = {
		{ 9, m_iLaunchType > 0 ? m_iLaunchType : 1 },
		{ 10, m_iFlightpathType > 0 ? m_iFlightpathType : 1 },
		{ 11, m_iDetonateType > 0 ? m_iDetonateType : 1 },
		{ 12, m_iPayloadType > 0 ? m_iPayloadType : 1 },
	};

	for (int i = 0; i < 4; ++i)
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgSliderX, nullptr, m_pPlayer->pev);
		WRITE_BYTE(s_rgSliders[i].iId);
		WRITE_BYTE(s_rgSliders[i].iValue);
		MESSAGE_END();
	}
}

// CORRECTION (2026-09-05): this class had no Holster() override at all
// - confirmed via client.dll's mirrored weapon-prediction class (Vtable
// slot 65, findings/client/client_weapons.md's open point) that the
// real CDml::Holster() exists and resets the lock-on sprite/sound state
// alongside the shared generic Holster tail. This SDK's PrimaryAttack
// only plays "dml_lock.wav" as a one-shot (not a looping channel), so
// there is no stuck sound to stop server-side; added for consistency
// with weapon_beamgun/weapon_gausspistol/weapon_minigun's identical
// m_flNextAttack reset pattern.
void CDml::Holster()
{
	m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.5;

	// Beim Wegstecken verliert der Client die Zielmarkierung.
	if (m_bLockOnActive)
	{
		m_bLockOnActive = false;
		SendDmlCrossState(0);
	}
}

// Client-Element CHudDmlCross: Retail sendet Byte 0 (aus), 1 (Ziel),
// 2 (Homing-Lock, Flightpath 2) oder 3 (weiterer Zustand). Beleg:
// 0x10082ad2..0x10082b13 sendet im Launch-2-Zweig bei Flightpath==2 (ebx=2)
// `push ebx` als Modusbyte, nachdem FUN_10083b60 ein Ziel geliefert hat.
void CDml::SendDmlCrossState(int iMode)
{
	if (!m_pPlayer)
		return;

	MESSAGE_BEGIN(MSG_ONE, gmsgDmlCross, NULL, m_pPlayer->pev);
	WRITE_BYTE(iMode);
	MESSAGE_END();

	if (CVAR_GET_FLOAT("gm_info") > 0.0f)
		ALERT(at_console, "[dml] cross: mode=%d locked=%d flight=%d\n",
			iMode, m_bLockOnActive ? 1 : 0, m_iFlightpathType);
}

void CDml::UpdateLockOnState()
{
	if (!m_pPlayer)
		return;

	const bool locked = FindLockOnTarget() != nullptr;
	if (locked == m_bLockOnActive)
		return;

	m_bLockOnActive = locked;
	const int iMode = locked ? (m_iFlightpathType == 2 ? 2 : 1) : 0;
	SendDmlCrossState(iMode);
}

// Reproduces the intent of FUN_10083b60: a crosshair traceline check
// against a living, damageable monster - see file header.
CBaseEntity* CDml::FindLockOnTarget()
{
	UTIL_MakeVectors(m_pPlayer->pev->v_angle);
	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecEnd = vecSrc + gpGlobals->v_forward * 4096;

	TraceResult tr;
	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, m_pPlayer->edict(), &tr);

	if (tr.flFraction >= 1.0)
		return nullptr;

	CBaseEntity* pEntity = CBaseEntity::Instance(tr.pHit);
	if (pEntity && pEntity->IsAlive() && 0 != pEntity->pev->takedamage)
		return pEntity;

	return nullptr;
}

// Retail-Spawner (FUN_10082f70 + FUN_10082ed0): legt eine Rakete an, setzt
// Flightpath (+0x27c), Payload (+0x280), Detonate (+0x284), Geschwindigkeit
// (900, unter Wasser 600) und die seitliche Paar-Verschiebung side*5.
CDmlRocket* CDml::SpawnDmlRocket(int iSide, bool bSpiral)
{
	UTIL_MakeVectors(m_pPlayer->pev->v_angle);
	Vector vecSrc = m_pPlayer->GetGunPosition() + gpGlobals->v_forward * 16.0f
		- gpGlobals->v_up * 12.0f + gpGlobals->v_right * 8.0f;
	// Retail FUN_10082ed0 (Decompilat/Disasm 0x10082ed0): verschiebt den
	// Spawn-Ursprung um side*5 entlang des Right-Vektors (nicht die
	// Geschwindigkeit); sonst starten beide Spiralraketen am selben Punkt.
	if (iSide != 0)
		vecSrc = vecSrc + gpGlobals->v_right * ((float)iSide * 5.0f);

	CDmlRocket* pRocket = GetClassPtr((CDmlRocket*)nullptr);
	pRocket->pev->angles = m_pPlayer->pev->v_angle;
	pRocket->pev->origin = vecSrc;
	pRocket->m_iFlightpathType = m_iFlightpathType;
	pRocket->m_iSide = (iSide < 0) ? 2 : (iSide > 0 ? 1 : 0);
	pRocket->m_bSpiralFlightpath = bSpiral;
	pRocket->m_bGuided = (m_iFlightpathType == 2);

	// Payload/Detonate: Custom-Menue-Wert, sonst Inventar-Flag (belegter
	// Mechanismus aus dml_customization.cpp).
	if (m_iPayloadType > 0)
		pRocket->m_iPayloadType = m_iPayloadType;
	else if (m_pPlayer->HasPlayerItemFromID(WEAPON_CUST_DMLPAYLOAD))
		pRocket->m_iPayloadType = DML_PAYLOAD_CLUSTER;

	if (m_iDetonateType > 0)
		pRocket->m_iDetonateType = m_iDetonateType;
	else if (m_pPlayer->HasPlayerItemFromID(WEAPON_CUST_DMLDETONATE))
		pRocket->m_iDetonateType = DML_DETONATE_PROXIMITY;

	pRocket->Spawn();
	pRocket->pev->owner = m_pPlayer->edict();

	const float flSpeed = (m_pPlayer->pev->waterlevel == 3) ? 600.0f : 900.0f;
	pRocket->pev->velocity = gpGlobals->v_forward * flSpeed;
	if (pRocket->m_iDetonateType == DML_DETONATE_TIMED)
		pRocket->pev->dmgtime = gpGlobals->time + 2.0f;

	return pRocket;
}

// Retail FUN_10082d90: Einzelschuss (Flightpath 1/2), Ammo/Clip-Abzug,
// Sound, Rakete, Lock-Ziel fuer Homing, Rueckstoss -2.
void CDml::FireSingleRocket(CBaseEntity* pTarget)
{
	if (m_iClip <= 0)
		return;

	m_iClip--;
	SendWeaponAnim(5);
	EMIT_SOUND(m_pPlayer->edict(), CHAN_WEAPON, "weapons/dml_fire.wav", 1.0, ATTN_NORM);
	if (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		EMIT_SOUND(m_pPlayer->edict(), CHAN_ITEM, "weapons/dryfire.wav", 1.0, ATTN_NORM);

	CDmlRocket* pRocket = SpawnDmlRocket(0, false);
	if (pRocket && m_iFlightpathType == 2)
	{
		CBaseEntity* pLock = FindLockOnTarget();
		if (!pLock)
			pLock = pTarget;
		if (pLock)
			pRocket->m_hEnemy = pLock;
	}

	m_pPlayer->pev->punchangle.x -= 2.0f;
	pev->effects |= EF_MUZZLEFLASH;
	m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.75f;
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 2.0f;

	if (m_iClip == 0)
		EMIT_SOUND(m_pPlayer->edict(), CHAN_ITEM, "weapons/dml_reload.wav", 1.0, ATTN_NORM);

	if (CVAR_GET_FLOAT("gm_info") > 0.0f)
		ALERT(at_console, UTIL_VarArgs("[dml] single: launch=%d flight=%d payload=%d detonate=%d ziel=%d enemy=%d clip=%d\n",
			m_iLaunchType, m_iFlightpathType,
			pRocket ? pRocket->m_iPayloadType : -1, pRocket ? pRocket->m_iDetonateType : -1,
			(pTarget != nullptr) ? 1 : 0,
			(pRocket && pRocket->m_hEnemy != nullptr) ? 1 : 0, m_iClip));
}

// Retail FUN_10082ba0: Doppel-/Spiralpaar (Flightpath 3). Ab 2 Schuss zwei
// Geschwisterraketen (Sides 1/2, sibling-Referenzen), bei Rest-Clip 1 nur
// eine Rakete; Rueckstoss -2.
void CDml::FireSpiralPair()
{
	if (m_iClip >= 2)
	{
		m_iClip -= 2;
		EMIT_SOUND(m_pPlayer->edict(), CHAN_WEAPON, "weapons/dml_fire.wav", 1.0, ATTN_NORM);
		if (m_iClip == 0 || m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
			SendWeaponAnim(5);

		CDmlRocket* pA = SpawnDmlRocket(-1, true);
		CDmlRocket* pB = SpawnDmlRocket(1, true);
		if (pA && pB)
		{
			pA->m_hSibling = pB;
			pB->m_hSibling = pA;
		}

		m_pPlayer->pev->punchangle.x -= 2.0f;
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.75f;
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 2.0f;

		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
			ALERT(at_console, UTIL_VarArgs("[dml] spiral: rakete=2 launch=%d flight=%d clip=%d\n",
				m_iLaunchType, m_iFlightpathType, m_iClip));
	}
	else if (m_iClip == 1)
	{
		m_iClip--;
		SendWeaponAnim(5);
		EMIT_SOUND(m_pPlayer->edict(), CHAN_WEAPON, "weapons/dml_fire.wav", 1.0, ATTN_NORM);
		SpawnDmlRocket(0, true);
		m_pPlayer->pev->punchangle.x -= 2.0f;
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.75f;
		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
			ALERT(at_console, UTIL_VarArgs("[dml] spiral: rakete=1 launch=%d flight=%d clip=%d\n",
				m_iLaunchType, m_iFlightpathType, m_iClip));
	}
	else
	{
		PlayEmptySound();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.25f;
	}
}

// Retail CDml::PrimaryAttack (0x100829e0): LAUNCH (+0xc4) und FLIGHTPATH
// (+0xc8) steuern den Schuss:
//   Launch 1 (WHEN FIRED): schiesst sofort; Flightpath 1/2 -> Einzelschuss,
//     Flightpath 3 (SPIRAL) -> Doppelpaar.
//   Launch 2 (WHEN TARGETTED): schiesst nur mit Lock-Ziel (sonst kein Schuss,
//     kein Ammo-Abzug, NextAttack +0.1; bei Clip 0 Auto-Reload nach 2 s);
//     Flightpath 3 -> Doppelpaar + NextAttack +0.75, sonst Einzelschuss.
//   Launch 3/4 (unbelegte Optionswerte): kein Schuss (ausser Spiral).
// Flightpath: 1 guided (FollowThink; ohne laser_spot gerade), 2 homing
// (TrackTarget mit Lock-Ziel), 3 spiral (RocketThink, Paar).
void CDml::PrimaryAttack()
{
	if (m_iClip <= 0)
	{
		if (m_iLaunchType == 2 && m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] > 0
			&& (gpGlobals->time - m_flLastShot) > 2.0f)
		{
			Reload();
			return;
		}
		PlayEmptySound();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.25;
		return;
	}

	m_flLastShot = gpGlobals->time;

	CBaseEntity* pTarget = nullptr;
	if (m_iLaunchType == 2)
	{
		pTarget = FindLockOnTarget();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.1f;
		if (!pTarget)
		{
			if (CVAR_GET_FLOAT("gm_info") > 0.0f)
				ALERT(at_console, "[dml] kein lock-ziel (launch=2)\n");
			return;
		}
		EMIT_SOUND(m_pPlayer->edict(), CHAN_ITEM, "weapons/dml_lock.wav", 1.0, ATTN_NORM);

		if (m_iFlightpathType == 3)
		{
			FireSpiralPair();
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.75f;
			return;
		}
	}
	else
	{
		if (m_iFlightpathType == 3)
		{
			FireSpiralPair();
			return;
		}
		if (m_iLaunchType != 1)
			return;
	}

	FireSingleRocket(pTarget);
}

// Empfaenger fuer "cust_<Option><Wert>" (dlls/client.cpp, Retail FUN_100405b0).
// Ohne diese Methode blieb das Umschalten auf Granaten-Payload bzw.
// Zeitzuender wirkungslos - die Rakete las nur die Inventar-Flags.
void CDml::ApplyCustomSetting(char option, int value)
{
	if (value < 1 || value > 4)
		return;

	if (option == '1')
	{
		m_iLaunchType = value;
	}
	else if (option == '2')
	{
		m_iFlightpathType = value;
		m_iFlightpathGuided = (value == 1) ? 1 : 0;
	}
	else if (option == '3')
	{
		m_iDetonateType = value;
	}
	else if (option == '4')
	{
		m_iPayloadType = value;
	}

	// Retail 0x10082840: hoechstens alle 4 s (Feld +0x2e) SendWeaponAnim(6,0)
	// (Vtable +0x150) und danach "weapons/dml_customize.wav" auf Kanal 1 mit
	// Lautstaerke 0.95..1.0 (RANDOM_FLOAT), Attenuation 0.8 und Pitch
	// 93..107 (0x5d + Zufall 0..14). Frueher standen Lautstaerke 1.0 und
	// Pitch 100..114 im Port - das war vertauscht/umgekehrt.
	if (m_pPlayer && gpGlobals->time > m_flNextCustomSound)
	{
		SendWeaponAnim(6, 0);
		EMIT_SOUND_DYN(m_pPlayer->edict(), CHAN_WEAPON,
			"weapons/dml_customize.wav", RANDOM_FLOAT(0.95f, 1.0f), 0.8f, 0,
			0x5d + RANDOM_LONG(0, 14));
		m_flNextCustomSound = gpGlobals->time + 4.0f;
		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
			ALERT(at_console, UTIL_VarArgs("[dml] anpassung: option=%c wert=%d anim=6 t=%.2f\n",
				option, value, gpGlobals->time));
	}

	SendCustomSliders();
}

// Retail CDml::Reload ist im Vtable-Slot 88 unter 0x100835a0 vorhanden (siehe
// Dateikopf). Ohne eigene Implementierung blieb m_iClip dauerhaft 0, weil die
// Basisklasse nur den Standardpfad anbietet und PrimaryAttack bei m_iClip<=0
// sofort mit PlayEmptySound zurueckkehrt - deshalb schoss der Raketenwerfer nie.
void CDml::Reload()
{
	if (m_iClip >= 2)
		return;

	if (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		return;

	// v_dml.mdl: Sequenz 2 = reloadboth (1.64 s), 3/4 = reloadleft/right,
	// 5 = fire, 7 = draw (Enum im SDK passt nicht zum Modell, siehe
	// findings/weapons/anim_index_abgleich_2026-11-01.md).
	DefaultReload(2, 2, 1.64f);
	EMIT_SOUND(m_pPlayer->edict(), CHAN_ITEM, "weapons/dml_reload.wav", 1.0, ATTN_NORM);
}

void CDml::SecondaryAttack()
{
	if (m_iClip < 2)
	{
		PlayEmptySound();
		m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 0.25;
		return;
	}

	m_iClip -= 2;

	UTIL_MakeVectors(m_pPlayer->pev->v_angle);
	Vector vecSrc = m_pPlayer->GetGunPosition();

	// Nachtrag 2026-09-06: echte Retail-Mechanik (FUN_10082ba0) verlinkt
	// beide Raketen des Doppelschusses als Geschwisterpaar mit
	// Seiten-ID 1/2 - siehe CDmlRocket-Klassenkommentar.
	bool bSpiral = m_pPlayer->HasPlayerItemFromID(WEAPON_CUST_DMLFLIGHTPATH);
	CDmlRocket* pRockets[2] = {nullptr, nullptr};
	int iIdx = 0;
	for (int i = -1; i <= 1; i += 2, iIdx++)
	{
		CDmlRocket* pRocket = GetClassPtr((CDmlRocket*)nullptr);
		pRocket->pev->angles = m_pPlayer->pev->v_angle;
		pRocket->pev->origin = vecSrc + gpGlobals->v_right * (i * 6);
		pRocket->m_bGuided = false;
		pRocket->m_iFlightpathType = 3;
		pRocket->m_iSide = iIdx + 1;
		pRocket->m_bSpiralFlightpath = bSpiral;
		if (m_pPlayer->HasPlayerItemFromID(WEAPON_CUST_DMLPAYLOAD))
			pRocket->m_iPayloadType = DML_PAYLOAD_CLUSTER;
		pRocket->Spawn();
		pRocket->pev->owner = m_pPlayer->edict();
		pRocket->pev->velocity = gpGlobals->v_forward * DML_ROCKET_SPEED_BURST + gpGlobals->v_right * (i * 20);
		pRockets[iIdx] = pRocket;
	}
	if (pRockets[0] && pRockets[1])
	{
		pRockets[0]->m_hSibling = pRockets[1];
		pRockets[1]->m_hSibling = pRockets[0];
	}

	EMIT_SOUND(m_pPlayer->edict(), CHAN_WEAPON, "weapons/dml_fire.wav", 1.0, ATTN_NORM);
	EMIT_SOUND(m_pPlayer->edict(), CHAN_ITEM, "weapons/dml_dualreload.wav", 1.0, ATTN_NORM);
	SendWeaponAnim(0);

	m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 1.5;
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 2.0;
}

void CDml::WeaponIdle()
{
	// Lock-Zustand regelmaessig pruefen (Client zeigt das DmlCross-Reticle).
	if (UTIL_WeaponTimeBase() >= m_flNextLockCheck)
	{
		m_flNextLockCheck = UTIL_WeaponTimeBase() + 0.1f;
		UpdateLockOnState();
	}

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	SendWeaponAnim(0);
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + RANDOM_FLOAT(10, 15);
}
