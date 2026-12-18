//=========================================================
// The Gunman Chronicles drivable Battle Tank system - a genuinely new
// entity family with no stock SDK counterpart at all (vehicle_tank,
// vehicle_tank_body/turret/barrel, trigger_tank/trigger_tankoutofgas/
// trigger_tankshell/trigger_tankeject, plus the runtime-only
// vehicle_tank_shell/vehicle_tank_rocket projectiles).
//
// Decompiled from gunman.dll and cross-verified against
// findings/entities/tank_vehicle_system.md (8 prior sessions of
// research on this exact system) - re-verified this session rather
// than taken on faith: constructor @0x100989d0, BuildVehicleThink
// @0x10098ee0, UseVehicle @0x1009e520, WithoutPlayerThink @0x10099270,
// CVehicleTankBSP::TankBSPUse/WaitThink @0x1009f7e0/0x1009f860, the
// eject/dismount routine @0x1009e950 and its jump-safety gate
// @0x1009e850, and all 4 trigger_tank* classes' Spawn/Touch/Use
// (@0x1009fb50/0x1009fbf0, 0x1009fd00/0x1009fda0, 0x1009f940/0x1009f9e0,
// 0x1005b5a0/0x1005b5b0) - all freshly decompiled this session, not
// just copied from the findings doc.
//
// The 2026-09-06 pass additionally re-decompiled the complete mount/input/
// camera/model-control chain plus the corresponding client HUD handlers.
// Remaining approximations are called out at their implementation sites;
// in particular the SDK implementation uses a conservative hull trace in
// place of Retail's larger custom vehicle-physics helpers.
//=========================================================

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "player.h"
#include "gamerules.h"
#include "weapons.h"
#include "saverestore.h"
#include "effects.h"
#include "explode.h"
#include "shake.h"
#include "soundent.h"
#include "UserMessages.h"
#include "dbg_log.h"

#define SF_TANK_NO_TURRET_WEAPONS 1
#define SF_TANK_NO_MACHINEGUNS 2

// BUG FIX 2026-11-01 (Nutzerbericht: Geschosse explodieren im Panzer, wenn man mit der Hauptwaffe schiesst):
// Geschoss und Rakete starten am Rohr (m_pBarrel), also innerhalb des Panzerkoerpers. Ihre Touch-Funktionen
// trafen daher sofort den eigenen Panzer, seine Teile (vehicle_tank_body/turret/barrel) oder den Fahrer.
// Diese Hilfsfunktion ignoriert genau diese Ziele. Der Fahrer wird ueber den Abstand zum Panzer erkannt
// (Naeherung, nicht Retail-belegt). Andere Ziele bleiben unveraendert.
static bool IgnoreOwnTankTarget(CBaseEntity* pOther, entvars_t* pevProjectile)
{
	if (pOther == nullptr || pevProjectile == nullptr)
		return false;
	if (pevProjectile->owner != nullptr && pOther->edict() == pevProjectile->owner)
		return true;
	if (FClassnameIs(pOther->pev, "vehicle_tank") ||
		FClassnameIs(pOther->pev, "vehicle_tank_body") ||
		FClassnameIs(pOther->pev, "vehicle_tank_turret") ||
		FClassnameIs(pOther->pev, "vehicle_tank_barrel"))
		return true;
	if (pOther->IsPlayer() && pevProjectile->owner != nullptr)
	{
		const Vector vecTank = VARS(pevProjectile->owner)->origin;
		if ((pOther->pev->origin - vecTank).Length() < 120.0f)
			return true;
	}
	return false;
}

class CVehicleTank;

//=========================================================
// vehicle_tank_body / vehicle_tank_turret / vehicle_tank_barrel -
// CVehicleTankBSP. The three physical brush-model pieces, each placed
// separately in the map and linked to their controller via a shared
// "vehicle_id". Use() forwards to the matching CVehicleTank::UseVehicle
// so a mapper (or the player) can trigger any of the three parts to
// mount the vehicle.
//=========================================================
class CVehicleTankBSP : public CBaseEntity
{
public:
	void Spawn() override;
	bool KeyValue(KeyValueData* pkvd) override;
	void Use(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value) override;
	// BUG FIX (2026-09-05, live gameplay report): "einsteigen
	// funktioniert nicht". CBaseEntity's default ObjectCaps() only
	// returns FCAP_ACROSS_TRANSITION - no use-capability bit at all.
	// CBasePlayer::PlayerUse() (player.cpp) gates its whole +use
	// traceline dispatch on
	// `pObject->ObjectCaps() & (FCAP_IMPULSE_USE|FCAP_CONTINUOUS_USE|FCAP_ONOFF_USE)`
	// before ever calling Use() - without this override that check
	// always failed, so the already-correct Use()-forwarding chain
	// below was simply never reached. Matches the same idiom already
	// used on CVehicleTank itself.
	int ObjectCaps() override { return (CBaseEntity::ObjectCaps() & ~FCAP_ACROSS_TRANSITION) | FCAP_IMPULSE_USE; }
	void EXPORT WaitThink();
	bool Save(CSave& save) override;
	bool Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];

	int m_iVehicleID = 1;
};
LINK_ENTITY_TO_CLASS(vehicle_tank_body, CVehicleTankBSP);
LINK_ENTITY_TO_CLASS(vehicle_tank_turret, CVehicleTankBSP);
LINK_ENTITY_TO_CLASS(vehicle_tank_barrel, CVehicleTankBSP);

TYPEDESCRIPTION CVehicleTankBSP::m_SaveData[] =
{
	DEFINE_FIELD(CVehicleTankBSP, m_iVehicleID, FIELD_INTEGER),
};

IMPLEMENT_SAVERESTORE(CVehicleTankBSP, CBaseEntity);

bool CVehicleTankBSP::KeyValue(KeyValueData* pkvd)
{
	if (FStrEq(pkvd->szKeyName, "vehicle_id"))
	{
		m_iVehicleID = atoi(pkvd->szValue);
		return true;
	}

	return CBaseEntity::KeyValue(pkvd);
}

void CVehicleTankBSP::Spawn()
{
	SET_MODEL(ENT(pev), STRING(pev->model));
	pev->movetype = MOVETYPE_PUSH;
	pev->solid = SOLID_BSP;

	// Retail intentionally maps all three BSP parts as additive/alpha zero.
	// They are moving collision hulls only; models/tank.mdl on the controller
	// supplies the complete visible and animated vehicle.

	UTIL_SetOrigin(pev, pev->origin);

	// DispatchUse reaches the overridden virtual Use() directly. Do not also
	// install it as a saved callback: Xash then expects a standalone EXPORT
	// symbol and reports "No EXPORT" while restoring the map entity.
	SetThink(&CVehicleTankBSP::WaitThink);
	pev->nextthink = pev->ltime + 1.0;
}

void CVehicleTankBSP::WaitThink()
{
	pev->nextthink = pev->ltime + 1.0;
}

// CVehicleTankBSP::Use is defined further down, after CVehicleTank is
// fully declared (it needs to call CVehicleTank::Use on the matching
// controller entity).

//=========================================================
// vehicle_tank - CVehicleTank. The controller owns the complete visible
// models/tank.mdl and its animation/bone controllers. The three linked BSP
// entities remain invisible and provide the moving collision geometry.
//=========================================================
class CVehicleTank : public CBaseMonster
{
public:
	void Spawn() override;
	void Precache() override;
	bool KeyValue(KeyValueData* pkvd) override;
	void Use(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value) override;
	int ObjectCaps() override { return (CBaseMonster::ObjectCaps() & ~FCAP_ACROSS_TRANSITION) | FCAP_IMPULSE_USE; }
	bool OnControls(entvars_t* pevTest) override { return m_pDriver && pevTest == m_pDriver->pev; }
	// The trigger_tank*/TouchTank family gates on Classify()==2, which the
	// decompiled code only observed to be true for a currently-manned
	// tank - reproduced directly via the driver pointer rather than a
	// separate flag.
	int Classify() override { return m_pDriver ? 2 : CLASS_NONE; }
	CBaseEntity* GetDriver() const { return m_pDriver; }

	void EXPORT BuildVehicleThink();
	void EXPORT WithPlayerThink();
	void EXPORT WithoutPlayerThink();

	void Dismount();
	void FireChassisWeapon();
	void FireRocket();
	void FireAutoCannon();
	void UpdateVehicleParts();
	void UpdateDriverCamera();
	void SendTankState(int state);
	void SendTankBodyState(int state);
	bool Save(CSave& save) override;
	bool Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];

	int m_iVehicleID = 1;
	// Retail constructor initializes C++ object offset +0x2ec to state 2.
	// trigger_tankoutofgas sets it to 0; gascan refueling advances 0 -> 3 -> 2.
	int m_iFuelState = 2;
	float m_flVolume = 1.0;

	CBaseEntity* m_pBarrel = nullptr;
	CBaseEntity* m_pTurret = nullptr;
	CBaseEntity* m_pBody = nullptr;

	// BUG FIX (2026-09-06, live gameplay report: "sieht aus wie ein Block,
	// nicht als Panzer erkennbar"). vehicle_tank_body/_turret/_barrel are
	// three separately-shaped BSP brushes placed by the mapper; checked
	// against all 8 retail map placements (end1/city3a/west5b/west6b/
	// west6c/west6d/west6e), turret/barrel always share body's X/Y exactly
	// and are offset only in Z (~+60/+72 units) - the turret sits on top of
	// the hull, the barrel above that. WithoutPlayerThink previously
	// collapsed all three onto the SAME origin every tick
	// (m_pTurret->pev->origin = m_pBody->pev->origin), stacking the three
	// distinct brush shapes on top of each other into what looks like a
	// single indistinct block. WithPlayerThink didn't move turret/barrel at
	// all while driving, so they'd visibly detach and stay behind. Fixed by
	// caching each part's original offset from the body once (below) and
	// re-applying it every tick instead of snapping to an identical origin.
	Vector m_vecTurretOffset = g_vecZero;
	Vector m_vecBarrelOffset = g_vecZero;

	CBaseEntity* m_pDriver = nullptr;
	float m_flChassisSpeed = 0;
	float m_flChassisTurnRate = 0;
	float m_flNextDriveUpdate = 0;
	float m_flNextChassisFire = 0;
	bool m_bWallContact = false;
	float m_flNextBreakDebris = 0;
	int m_iGibRock = 0;
	int m_iGibMetal = 0;
	int m_iGibWood = 0;
	float m_flNextRocketFire = 0;
	float m_flNextJumpCheck = 0;
	float m_flNextAutoCannonFire = 0;
	int m_iAutoCannonSide = 0; // toggles GetAttachment 3/2 (Retail +0x31c)
	unsigned short m_usTankMG = 0; // Retail: events/tankmguns.sc
	float m_flNextBodyHud = 0;
	float m_flNextRamSound = 0;
	int m_iLastTurretHudFrame = -1;
};
LINK_ENTITY_TO_CLASS(vehicle_tank, CVehicleTank);

TYPEDESCRIPTION CVehicleTank::m_SaveData[] =
{
	DEFINE_FIELD(CVehicleTank, m_iVehicleID, FIELD_INTEGER),
	DEFINE_FIELD(CVehicleTank, m_iFuelState, FIELD_INTEGER),
	DEFINE_FIELD(CVehicleTank, m_flVolume, FIELD_FLOAT),
	DEFINE_FIELD(CVehicleTank, m_pBarrel, FIELD_CLASSPTR),
	DEFINE_FIELD(CVehicleTank, m_pTurret, FIELD_CLASSPTR),
	DEFINE_FIELD(CVehicleTank, m_pBody, FIELD_CLASSPTR),
	DEFINE_FIELD(CVehicleTank, m_vecTurretOffset, FIELD_VECTOR),
	DEFINE_FIELD(CVehicleTank, m_vecBarrelOffset, FIELD_VECTOR),
	DEFINE_FIELD(CVehicleTank, m_pDriver, FIELD_CLASSPTR),
	DEFINE_FIELD(CVehicleTank, m_flChassisSpeed, FIELD_FLOAT),
	DEFINE_FIELD(CVehicleTank, m_flChassisTurnRate, FIELD_FLOAT),
	DEFINE_FIELD(CVehicleTank, m_flNextDriveUpdate, FIELD_TIME),
	DEFINE_FIELD(CVehicleTank, m_flNextChassisFire, FIELD_TIME),
	DEFINE_FIELD(CVehicleTank, m_flNextRocketFire, FIELD_TIME),
	DEFINE_FIELD(CVehicleTank, m_flNextJumpCheck, FIELD_TIME),
	DEFINE_FIELD(CVehicleTank, m_flNextAutoCannonFire, FIELD_TIME),
	DEFINE_FIELD(CVehicleTank, m_flNextBodyHud, FIELD_TIME),
	DEFINE_FIELD(CVehicleTank, m_iLastTurretHudFrame, FIELD_INTEGER),
};

IMPLEMENT_SAVERESTORE(CVehicleTank, CBaseMonster);

bool CVehicleTank::KeyValue(KeyValueData* pkvd)
{
	if (FStrEq(pkvd->szKeyName, "vehicle_id"))
	{
		m_iVehicleID = atoi(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "vehicle_volume"))
	{
		m_flVolume = atof(pkvd->szValue);
		return true;
	}

	return CBaseMonster::KeyValue(pkvd);
}

void CVehicleTank::Precache()
{
	PrecacheModel("models/tank.mdl");

	// Retail 0x1009f1f0 (Chassis-MG): spielt events/tankmguns.sc (Flags 2).
	m_usTankMG = PRECACHE_EVENT(1, "events/tankmguns.sc");
	PrecacheModel("models/rocket.mdl");
	PrecacheModel("models/artillary.mdl");
	PrecacheModel("models/dmlrocket.mdl");
	PrecacheModel("sprites/muzzleflash1.spr");
	PrecacheModel("sprites/smoke.spr");
	PrecacheSound("weapons/rocket1.wav");
	PrecacheSound("weapons/explode4.wav");
	PrecacheSound("tank/scrapewall.wav");
	PrecacheSound("tank/glug.wav");
	PrecacheSound("tank/startup.wav");
	PrecacheSound("tank/turn.wav");
	PrecacheSound("tank/ramwall.wav");
	PrecacheSound("tank/outofgas.wav");
	PrecacheSound("tank/powerdown.wav");
	PrecacheSound("tank/engineidle.wav");
	PrecacheSound("tank/firering.wav");
	PrecacheSound("ambience/flameburst1.wav");
	// Retail Tank-Precache zieht die drei Gib-Modelle fuer TE_BREAKMODEL
	// beim Wandaufprall (FUN_1009ed30) vor.
	m_iGibRock = PrecacheModel("models/rockgibs.mdl");
	m_iGibMetal = PrecacheModel("models/metalgibs.mdl");
	m_iGibWood = PrecacheModel("models/woodgibs.mdl");
}

void CVehicleTank::Spawn()
{
	Precache();
	pev->movetype = MOVETYPE_PUSHSTEP;
	pev->solid = SOLID_TRIGGER;
	pev->takedamage = DAMAGE_NO;
	pev->effects &= ~EF_NODRAW;
	SET_MODEL(ENT(pev), "models/tank.mdl");
	UTIL_SetSize(pev, Vector(-64, -64, 12), Vector(64, 64, 48));
	UTIL_SetOrigin(pev, pev->origin);
	pev->sequence = 0;
	pev->frame = 0;

	SetThink(&CVehicleTank::BuildVehicleThink);
	pev->nextthink = gpGlobals->time + 0.3;
}

void CVehicleTank::BuildVehicleThink()
{
	m_pBarrel = NULL;
	CBaseEntity* pEnt = NULL;
	while ((pEnt = UTIL_FindEntityByClassname(pEnt, "vehicle_tank_barrel")) != NULL)
	{
		if (((CVehicleTankBSP*)pEnt)->m_iVehicleID == m_iVehicleID)
		{
			m_pBarrel = pEnt;
			break;
		}
	}
	pEnt = NULL;
	while ((pEnt = UTIL_FindEntityByClassname(pEnt, "vehicle_tank_turret")) != NULL)
	{
		if (((CVehicleTankBSP*)pEnt)->m_iVehicleID == m_iVehicleID)
		{
			m_pTurret = pEnt;
			break;
		}
	}
	pEnt = NULL;
	while ((pEnt = UTIL_FindEntityByClassname(pEnt, "vehicle_tank_body")) != NULL)
	{
		if (((CVehicleTankBSP*)pEnt)->m_iVehicleID == m_iVehicleID)
		{
			m_pBody = pEnt;
			break;
		}
	}

	if (!m_pBarrel || !m_pTurret || !m_pBody)
	{
		ALERT(at_error, "WARNING: VehicleID %d did NOT Link to all 3 parts\n", m_iVehicleID);
		pev->nextthink = gpGlobals->time + 1.0;
		return;
	}

	// Exact retail assembly distances. The mapped BSP origins use the same
	// vertical stack (body +0, turret +60, barrel +72), while the controller's
	// Studio model renders the complete tank.
	m_vecTurretOffset = Vector(0, 0, 60);
	m_vecBarrelOffset = Vector(0, 0, 72);

	SetThink(&CVehicleTank::WithoutPlayerThink);
	pev->nextthink = gpGlobals->time + 0.1;
	UTIL_SetOrigin(pev, m_pBody->pev->origin);
	UpdateVehicleParts();
}

void CVehicleTank::Use(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value)
{
	ALERT(at_aiconsole, "[tank] use activator=%s type=%d driver=%d\n",
		pActivator ? STRING(pActivator->pev->classname) : "none", (int)useType, m_pDriver != NULL);

	if (!pActivator || !pActivator->IsPlayer())
		return;

	if (m_pDriver)
	{
		if (pActivator == m_pDriver && useType == USE_OFF)
			Dismount();
		return;
	}

	auto pPlayer = static_cast<CBasePlayer*>(pActivator);
	m_pDriver = pPlayer;
	pPlayer->m_pTank = this;
	pPlayer->m_pVehicle = this; // Retail UseVehicle: player+0x270 EHANDLE -> tank

	// RE-bestaetigt (CVehicleTank::UseVehicle, 0x1009e520): der Fahrer wird
	// waehrend der Fahrt bewegungs-/kollisionslos und unsichtbar (die Sicht
	// laeuft ja ueber m_pBody), zusaetzlich immun gegen Lava-Schaden (der
	// Panzer schuetzt den Fahrer), und clientseitiges Waffen-/Kamera-Bob wird
	// deaktiviert, da die Sicht am Fahrzeug haengt statt am Spieler.
	pPlayer->pev->movetype = MOVETYPE_NOCLIP;
	pPlayer->pev->solid = SOLID_NOT;
	pPlayer->pev->effects |= EF_NODRAW;
	pPlayer->pev->flags |= FL_IMMUNE_LAVA;
	pPlayer->m_afPhysicsFlags |= PFLAG_ONLADDER | PFLAG_DUCKING;
	if (pPlayer->m_pActiveItem)
		pPlayer->m_pActiveItem->Holster();
	// CBasePlayer::PostThink treats a non-zero weaponmodel while m_pTank
	// is set as having switched away from vehicle controls and immediately
	// sends USE_OFF. Mirror CFuncTank::StartControl by clearing both models
	// after holstering; Deploy() in Dismount restores the active weapon.
	pPlayer->pev->weaponmodel = 0;
	pPlayer->pev->viewmodel = 0;
	CLIENT_COMMAND(pPlayer->edict(), "cl_bob 0\n");
	CLIENT_COMMAND(pPlayer->edict(), "cl_viewbob 0\n");

	m_flChassisSpeed = 0;
	m_flChassisTurnRate = 0;
	m_bWallContact = false;
	m_flNextDriveUpdate = gpGlobals->time;
	m_flNextJumpCheck = gpGlobals->time + 0.5f;

	SetThink(&CVehicleTank::WithPlayerThink);
	pev->nextthink = gpGlobals->time;
	DBG_LOG("TANK %d Mount driver=%d fuel=%d origin=(%.1f %.1f %.1f)", ENTINDEX(edict()),
		ENTINDEX(pPlayer->edict()), m_iFuelState, pev->origin.x, pev->origin.y, pev->origin.z);

	SendTankState(m_iFuelState == 0 ? 2 : 1);
	if (m_iFuelState == 0 && pPlayer->m_fHasTankGas)
	{
		EMIT_SOUND_DYN(pPlayer->edict(), CHAN_STATIC, "tank/glug.wav", m_flVolume, ATTN_NORM, 0, 100);
		pPlayer->m_fHasTankGas = false;
		pPlayer->m_fTankGasFlag279 = false;
		m_iFuelState = 3;
		ALERT(at_aiconsole, "[tank] refuel gas consumed fuel=3\n");
		pev->nextthink = gpGlobals->time + 5.0f;
	}
	else if (m_iFuelState == 2)
	{
		EMIT_SOUND_DYN(pPlayer->edict(), CHAN_STATIC, "tank/startup.wav", m_flVolume * 0.4f, ATTN_NORM, 0, 100);
	}
	EMIT_SOUND_DYN(pPlayer->edict(), CHAN_VOICE, "tank/engineidle.wav", 0, ATTN_NORM, 0, 100);
	EMIT_SOUND_DYN(pPlayer->edict(), CHAN_BODY, "tank/turn.wav", 0, ATTN_NORM, 0, 100);
	EMIT_SOUND_DYN(pPlayer->edict(), CHAN_ITEM, "tank/scrapewall.wav", 0, ATTN_NORM, 0, 100);
	UpdateDriverCamera();
}

void CVehicleTank::Dismount()
{
	if (!m_pDriver)
		return;

	auto pPlayer = static_cast<CBasePlayer*>(m_pDriver);
	DBG_LOG("TANK %d Dismount driver=%d fuel=%d origin=(%.1f %.1f %.1f)", ENTINDEX(edict()),
		ENTINDEX(pPlayer->edict()), m_iFuelState, pev->origin.x, pev->origin.y, pev->origin.z);
	pPlayer->m_pTank = nullptr;
	pPlayer->m_pVehicle = nullptr;

	// Symmetrischer Rueckbau des Use()-Zustands, RE-bestaetigt (Dismount-
	// Routine @0x1009e950): movetype=3(MOVETYPE_WALK)/solid=3(SOLID_SLIDEBOX)
	// im Original, EF_NODRAW- und FL_IMMUNE_LAVA-Bits geloescht, cl_bob auf
	// den Originalwert "0.01" zurueckgesetzt.
	pPlayer->pev->movetype = MOVETYPE_WALK;
	pPlayer->pev->solid = SOLID_SLIDEBOX;
	pPlayer->pev->effects &= ~EF_NODRAW;
	pPlayer->pev->flags &= ~FL_IMMUNE_LAVA;
	pPlayer->m_afPhysicsFlags &= ~(PFLAG_ONLADDER | PFLAG_DUCKING);
	if (pPlayer->m_pActiveItem)
		pPlayer->m_pActiveItem->Deploy();
	CLIENT_COMMAND(pPlayer->edict(), "cl_bob 0.01\n");
	CLIENT_COMMAND(pPlayer->edict(), "cl_viewbob 1\n");

	UTIL_MakeVectors(pev->angles);
	Vector vecExit = pev->origin - gpGlobals->v_forward * 96 + Vector(0, 0, 36);
	UTIL_SetOrigin(pPlayer->pev, vecExit);

	if (m_iFuelState == 2)
		EMIT_SOUND_DYN(pPlayer->edict(), CHAN_STATIC, "tank/powerdown.wav", m_flVolume, ATTN_NORM, 0, 100);
	pPlayer->m_fTankGasFlag279 = false;
	EMIT_SOUND_DYN(pPlayer->edict(), CHAN_VOICE, "common/null.wav", 0, ATTN_NORM, 0, 100);
	EMIT_SOUND_DYN(pPlayer->edict(), CHAN_BODY, "common/null.wav", 0, ATTN_NORM, 0, 100);
	EMIT_SOUND_DYN(pPlayer->edict(), CHAN_ITEM, "common/null.wav", 0, ATTN_NORM, 0, 100);
	SendTankState(0);

	m_pDriver = nullptr;
	m_flChassisSpeed = 0;
	m_flChassisTurnRate = 0;
	m_bWallContact = false;

	SetThink(&CVehicleTank::WithoutPlayerThink);
	pev->nextthink = gpGlobals->time;
}

void CVehicleTank::WithoutPlayerThink()
{
	pev->nextthink = gpGlobals->time + 0.02;
	if (!m_pBody)
	{
		SetThink(&CVehicleTank::BuildVehicleThink);
		return;
	}

	pev->sequence = 0;
	StudioFrameAdvance();
	UpdateVehicleParts();
}

void CVehicleTank::WithPlayerThink()
{
	pev->nextthink = gpGlobals->time + 0.02;

	if (!m_pDriver)
	{
		SetThink(&CVehicleTank::WithoutPlayerThink);
		return;
	}

	auto pPlayer = static_cast<CBasePlayer*>(m_pDriver);
	if (m_iFuelState == 3)
	{
		EMIT_SOUND_DYN(pPlayer->edict(), CHAN_STATIC, "tank/startup.wav", m_flVolume, ATTN_NORM, 0, 100);
		m_iFuelState = 2;
	}
	int buttons = pPlayer->pev->button;
	static float s_flNextTankDebug = 0.0f;
	if (s_flNextTankDebug <= gpGlobals->time)
	{
		DBG_LOG("TANK %d Input driver=%d fuel=%d buttons=0x%x origin=(%.1f %.1f %.1f) yaw=%.1f speed=%.1f turn=%.1f",
			ENTINDEX(edict()), ENTINDEX(pPlayer->edict()), m_iFuelState, buttons,
			pev->origin.x, pev->origin.y, pev->origin.z, pev->angles.y, m_flChassisSpeed, m_flChassisTurnRate);
		s_flNextTankDebug = gpGlobals->time + 1.0f;
	}

	// Retail FUN_100997d0 updates drive inputs every 0.1 s: throttle changes
	// speed by 40, coasts it toward zero by 25, and clamps at +/-250; steering
	// changes turn rate by 15, coasts by 25, and clamps at +/-100. Keep the
	// 0.02 s vehicle movement tick separate from that input cadence.
	if (m_flNextDriveUpdate <= gpGlobals->time)
	{
		m_flNextDriveUpdate = gpGlobals->time + 0.1f;
		if (m_iFuelState == 2)
		{
			if (FBitSet(buttons, IN_FORWARD))
				m_flChassisSpeed += 40.0f;
			if (FBitSet(buttons, IN_BACK))
				m_flChassisSpeed -= 40.0f;

			if (FBitSet(buttons, IN_MOVELEFT))
				m_flChassisTurnRate += 15.0f;
			if (FBitSet(buttons, IN_MOVERIGHT))
				m_flChassisTurnRate -= 15.0f;
		}
		if (!FBitSet(buttons, IN_FORWARD | IN_BACK) || m_iFuelState < 2)
		{
			if (m_flChassisSpeed <= 25.0f)
			{
				if (-25.0f <= m_flChassisSpeed)
					m_flChassisSpeed = 0;
				else
					m_flChassisSpeed += 25.0f;
			}
			else
				m_flChassisSpeed -= 25.0f;
		}
		m_flChassisSpeed = V_max(-250.0f, V_min(250.0f, m_flChassisSpeed));

		if (!FBitSet(buttons, IN_MOVELEFT | IN_MOVERIGHT) || m_iFuelState < 2)
		{
			if (m_flChassisTurnRate <= 25.0f)
			{
				if (-25.0f <= m_flChassisTurnRate)
					m_flChassisTurnRate = 0;
				else
					m_flChassisTurnRate += 25.0f;
			}
			else
				m_flChassisTurnRate -= 25.0f;
		}
		m_flChassisTurnRate = V_max(-100.0f, V_min(100.0f, m_flChassisTurnRate));

		// Retail FUN_100997d0: Motor-/Ketten-/Wandschleif-Sounds werden alle
		// 0.1 s mit SND_CHANGE_VOL (bzw. VOL|PITCH) nachgefuehrt.
		// engine: factor = abs(speed)*0.004; vol = (factor*0.3 + 0.3 wenn
		// fuel!=0) * m_flVolume; turn: abs(turn)*0.01, mind. factor, max 1.
		const float flSpeedFactor = fabsf(m_flChassisSpeed) * 0.004f;
		float flEngineVol = flSpeedFactor * 0.3f;
		if (m_iFuelState != 0)
			flEngineVol += 0.3f;
		flEngineVol *= m_flVolume;
		EMIT_SOUND_DYN(pPlayer->edict(), CHAN_VOICE, "tank/engineidle.wav", flEngineVol, 0.8f, SND_CHANGE_VOL, 100);
		float flTurnVol = fabsf(m_flChassisTurnRate) * 0.01f;
		if (flTurnVol < flSpeedFactor)
			flTurnVol = flSpeedFactor;
		if (flTurnVol > 1.0f)
			flTurnVol = 1.0f;
		flTurnVol *= m_flVolume;
		EMIT_SOUND_DYN(pPlayer->edict(), CHAN_BODY, "tank/turn.wav", flTurnVol, 0.8f, SND_CHANGE_VOL, 100);
		// scrapewall: Retail spielt es nur bei Wandkontakt (this+0x2b0 != 0)
		// mit fVar7*m_flVolume und Pitch 0x3c - ftol(speed); sonst Volumen 0.
		// Wandkontakt wird hier ueber den Kollisions-Trace genaehert.
		if (m_bWallContact)
		{
			int iPitch = 60 - (int)(fabsf(m_flChassisSpeed) * 0.1f);
			if (iPitch < 1) iPitch = 1;
			EMIT_SOUND_DYN(pPlayer->edict(), CHAN_ITEM, "tank/scrapewall.wav", flSpeedFactor * m_flVolume, 0.8f,
				SND_CHANGE_VOL | SND_CHANGE_PITCH, iPitch);
		}
		else
		{
			EMIT_SOUND_DYN(pPlayer->edict(), CHAN_ITEM, "tank/scrapewall.wav", 0.0f, 0.8f, SND_CHANGE_VOL, 100);
		}
	}

	pev->angles.y = UTIL_AngleMod(pev->angles.y + m_flChassisTurnRate * 0.02f);
	UTIL_MakeVectors(pev->angles);
	Vector vecWanted = pev->origin + gpGlobals->v_forward * (m_flChassisSpeed * 0.02f);

	// The trace starts inside the tank's own three BSP hulls. Temporarily
	// exclude just those linked parts, otherwise the trace is start-solid and
	// the vehicle can never move. The large SDK hull is the closest available
	// approximation to Retail's dedicated vehicle collision helpers.
	int iBodySolid = m_pBody->pev->solid;
	int iTurretSolid = m_pTurret->pev->solid;
	int iBarrelSolid = m_pBarrel->pev->solid;
	m_pBody->pev->solid = SOLID_NOT;
	m_pTurret->pev->solid = SOLID_NOT;
	m_pBarrel->pev->solid = SOLID_NOT;
	TraceResult tr;
	UTIL_TraceHull(pev->origin + Vector(0, 0, 24), vecWanted + Vector(0, 0, 24), dont_ignore_monsters, large_hull, edict(), &tr);
	m_pBody->pev->solid = iBodySolid;
	m_pTurret->pev->solid = iTurretSolid;
	m_pBarrel->pev->solid = iBarrelSolid;
	m_bWallContact = (tr.flFraction < 1.0f);
	if (tr.flFraction < 1.0f && m_flNextBodyHud < gpGlobals->time)
	{
		// Retail's collision helper selects TankBody state 1/2 from the
		// impact-side dot product and rate-limits the flash to 2 seconds.
		// The SDK hull trace supplies the closest equivalent normal; this
		// sign mapping is an explicit approximation of Retail's custom trace.
		const float impactSide = DotProduct(vecWanted - pev->origin, tr.vecPlaneNormal);
		SendTankBodyState(impactSide <= 0.0f ? 2 : 1);
		m_flNextBodyHud = gpGlobals->time + 2.0f;
		if (m_flNextRamSound < gpGlobals->time)
		{
			// Retail FUN_10099d40: Lautstaerke = (abs((int)(m_flLastSpeed*0.004))*0.5+0.3)*m_flVolume
			// (Geschwindigkeitswert +0x2e0; 0.004/0.5/0.3 aus .rdata), CHAN_STATIC,
			// 0.8-s-Sperre.
			float flRamVolume = (fabsf((float)(int)(m_flChassisSpeed * 0.004f)) * 0.5f + 0.3f) * m_flVolume;
			EMIT_SOUND_DYN(pPlayer->edict(), CHAN_STATIC, "tank/ramwall.wav", flRamVolume, ATTN_NORM, 0, 100);
			m_flNextRamSound = gpGlobals->time + 0.8f;
		}
		// Retail FUN_1009ed30: bei >50 u/s Wandaufprall TE_BREAKMODEL (8 Gibs,
		// life 0.1s, flags 0x40) mit Materialwahl aus der Wandtextur
		// (C/D/T/V=rockgibs, G=woodgibs, sonst metalgibs), 0.2-s-Sperre.
		if (fabsf(m_flChassisSpeed) > 50.0f && m_flNextBreakDebris < gpGlobals->time)
		{
			const char* pszTex = TRACE_TEXTURE(tr.pHit ? tr.pHit : edict(), tr.vecEndPos + tr.vecPlaneNormal * 1.0f, pev->origin);
			char chTex = 0;
			if (pszTex)
			{
				// Retail FUN_10050ee0/PM_FindTextureType: fuehrende
				// Sonderzeichen entfernen, Materialzeichen bestimmen.
				while (*pszTex == '+' || *pszTex == '-' || *pszTex == '{' ||
					*pszTex == '!' || *pszTex == '~' || *pszTex == ' ')
					++pszTex;
				chTex = *pszTex;
			}
			int iModel = m_iGibMetal;
			if (chTex == 'C' || chTex == 'D' || chTex == 'T' || chTex == 'V')
				iModel = m_iGibRock;
			else if (chTex == 'G')
				iModel = m_iGibWood;
			MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, tr.vecEndPos);
			WRITE_BYTE(TE_BREAKMODEL);
			WRITE_COORD(tr.vecEndPos.x);
			WRITE_COORD(tr.vecEndPos.y);
			WRITE_COORD(tr.vecEndPos.z);
			WRITE_COORD(1.0f);
			WRITE_COORD(1.0f);
			WRITE_COORD(1.0f);
			WRITE_COORD(RANDOM_FLOAT(-25.0f, 25.0f));
			WRITE_COORD(RANDOM_FLOAT(-25.0f, 25.0f));
			WRITE_COORD(RANDOM_FLOAT(0.0f, 25.0f));
			WRITE_BYTE(20);
			WRITE_SHORT(iModel);
			WRITE_BYTE(8);
			WRITE_BYTE(1);
			WRITE_BYTE(0x40);
			MESSAGE_END();
			m_flNextBreakDebris = gpGlobals->time + 0.2f;
		}
	}
	if (tr.flFraction > 0)
		UTIL_SetOrigin(pev, pev->origin + (vecWanted - pev->origin) * tr.flFraction);
	if (tr.flFraction < 1.0f)
		m_flChassisSpeed *= -0.2f;

	// Independent mouse aim: the BSP turret/barrel and the visible model's
	// four bone controllers all follow the driver's view, not chassis yaw.
	m_pTurret->pev->angles.y = pPlayer->pev->v_angle.y;
	m_pBarrel->pev->angles.y = pPlayer->pev->v_angle.y;
	m_pBarrel->pev->angles.x = V_max(-17.0f, V_min(90.0f, pPlayer->pev->v_angle.x));
	UpdateVehicleParts();
	UpdateDriverCamera();

	float flRelativeYaw = UTIL_AngleMod(m_pBarrel->pev->angles.y - pev->angles.y);
	SetBoneController(0, V_min(120.0f, flRelativeYaw));
	SetBoneController(1, V_min(120.0f, V_max(0.0f, flRelativeYaw - 120.0f)));
	SetBoneController(2, V_min(120.0f, V_max(0.0f, flRelativeYaw - 240.0f)));
	SetBoneController(3, UTIL_AngleDiff(m_pBarrel->pev->angles.x, m_pTurret->pev->angles.x));

	// Fairbank-Referenz: tankturret.spr ist im Uhrzeigersinn sortiert (Frame 0
	// oben, 4 rechts, 8 unten, 12 links). GoldSrc-Yaw steigt gegen den
	// Uhrzeigersinn, daher fuer die HUD-Anzeige negieren (Rechtsdrehung des
	// Turms = Frame-Anstieg, nicht Spiegelung).
	const float flHudYaw = UTIL_AngleMod(-flRelativeYaw);
	const int iHudFrame = ((int)(flHudYaw / 22.5f + 0.5f)) & 15;
	if (iHudFrame != m_iLastTurretHudFrame)
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgTurretPos, NULL, pPlayer->pev);
		WRITE_SHORT(iHudFrame);
		MESSAGE_END();
		m_iLastTurretHudFrame = iHudFrame;
	}

	// Nachtrag 2026-09-06 (Live-Report "wackelt hin und her wie ein
	// laufender Motor"): models/tank.mdl's Sequenzen 0/1 heissen laut
	// mdl_inspect.py real "offline"/"engine" - nicht "steht"/"faehrt", wie
	// hier bisher angenommen. Solange ein Fahrer drin ist, laeuft der
	// Motor (engineidle.wav wird bereits bei Use() gestartet) - Sequenz 1
	// ("engine", das Leerlauf-Wackeln) gehoert daher durchgehend hierher,
	// nicht nur bei aktiver Bewegung. Der bisherige Code sprang bei jedem
	// Abbremsen/Anhalten (m_flChassisSpeed knapp unter/ueber der 1.0-
	// Schwelle) zwischen Sequenz 0 ("offline", starre Pose) und 1 hin und
	// her - genau das gemeldete Wackeln. Sequenz 0 bleibt fuer
	// WithoutPlayerThink() (echter Motor-aus-Zustand, kein Fahrer).
	// Motormodell: solange Treibstoff vorhanden ist, laeuft Sequenz 1
	// ("engine"); nach trigger_tankoutofgas (Retail: FUN_10099d40
	// Motorstopp) steht der Panzer auf Sequenz 0 ("offline").
	pev->sequence = (m_iFuelState <= 1) ? 0 : 1;
	pev->framerate = (m_iFuelState <= 1) ? 0.0f : 1.0f;
	StudioFrameAdvance();

	if (m_iFuelState == 2 && FBitSet(buttons, IN_ATTACK) && !FBitSet(pev->spawnflags, SF_TANK_NO_MACHINEGUNS))
		FireChassisWeapon();

	if (m_iFuelState == 2 && FBitSet(buttons, IN_ATTACK2) && !FBitSet(pev->spawnflags, SF_TANK_NO_TURRET_WEAPONS))
		FireRocket();

	// RE-bestaetigt (2026-09-06, FUN_1009f1f0 gefunden beim Verfolgen des
	// pev->dmg-Punkts): eine dritte, bisher komplett unbekannte Waffe -
	// ein automatisch zielender Hitscan-Kanonenschuss, ausgeloest ueber
	// IN_DUCK (nicht IN_ATTACK/IN_ATTACK2!) statt eines eigenen Tasten-
	// Inputs, solange der Panzer nicht im Wasser ist (FL_SWIM-Check im
	// Original). Vorher komplett nicht reproduziert.
	if (m_iFuelState == 2 && FBitSet(buttons, IN_DUCK) && (pev->flags & FL_SWIM) == 0)
		FireAutoCannon();

	// Jump = emergency dismount, same routine as the driver-facing Use.
	if (FBitSet(buttons, IN_JUMP) && m_flNextJumpCheck < gpGlobals->time)
	{
		Dismount();
	}
}

void CVehicleTank::UpdateVehicleParts()
{
	if (!m_pBody || !m_pTurret || !m_pBarrel)
		return;

	UTIL_MakeVectors(pev->angles);
	Vector vecUp = gpGlobals->v_up;
	m_pBody->pev->angles = pev->angles;
	UTIL_SetOrigin(m_pBody->pev, pev->origin);
	UTIL_SetOrigin(m_pTurret->pev, pev->origin + vecUp * 60.0f);
	UTIL_SetOrigin(m_pBarrel->pev, pev->origin + vecUp * 72.0f);
}

void CVehicleTank::UpdateDriverCamera()
{
	if (!m_pDriver)
		return;

	auto pPlayer = static_cast<CBasePlayer*>(m_pDriver);
	UTIL_MakeVectors(pPlayer->pev->v_angle);
	Vector vecFocus = pev->origin + Vector(0, 0, 72);
	Vector vecWanted = vecFocus - gpGlobals->v_forward * 150.0f + Vector(0, 0, 28);
	int iBodySolid = m_pBody ? m_pBody->pev->solid : SOLID_NOT;
	int iTurretSolid = m_pTurret ? m_pTurret->pev->solid : SOLID_NOT;
	int iBarrelSolid = m_pBarrel ? m_pBarrel->pev->solid : SOLID_NOT;
	if (m_pBody) m_pBody->pev->solid = SOLID_NOT;
	if (m_pTurret) m_pTurret->pev->solid = SOLID_NOT;
	if (m_pBarrel) m_pBarrel->pev->solid = SOLID_NOT;
	TraceResult tr;
	UTIL_TraceLine(vecFocus, vecWanted, ignore_monsters, edict(), &tr);
	if (m_pBody) m_pBody->pev->solid = iBodySolid;
	if (m_pTurret) m_pTurret->pev->solid = iTurretSolid;
	if (m_pBarrel) m_pBarrel->pev->solid = iBarrelSolid;
	UTIL_SetOrigin(pPlayer->pev, tr.vecEndPos);
	pPlayer->pev->velocity = g_vecZero;
}

void CVehicleTank::SendTankState(int state)
{
	CBaseEntity* pRecipient = m_pDriver;
	if (!pRecipient)
		return;
	MESSAGE_BEGIN(MSG_ONE, gmsgTank, NULL, pRecipient->pev);
	WRITE_SHORT(state);
	MESSAGE_END();
}

void CVehicleTank::SendTankBodyState(int state)
{
	if (!m_pDriver)
		return;
	MESSAGE_BEGIN(MSG_ONE, gmsgTankBody, NULL, m_pDriver->pev);
	WRITE_SHORT(state);
	MESSAGE_END();
}

void CVehicleTank::FireChassisWeapon()
{
	ALERT(at_aiconsole, "[tank] fire chassis\n");
	if (m_flNextChassisFire > gpGlobals->time)
		return;
	m_flNextChassisFire = gpGlobals->time + 0.15;
	DBG_LOG("TANK %d FireChassisWeapon driver=%d", ENTINDEX(edict()), m_pDriver ? ENTINDEX(m_pDriver->edict()) : 0);

	MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, m_pBarrel->pev->origin);
	WRITE_BYTE(TE_SPRITE);
	WRITE_COORD(m_pBarrel->pev->origin.x);
	WRITE_COORD(m_pBarrel->pev->origin.y);
	WRITE_COORD(m_pBarrel->pev->origin.z);
	WRITE_SHORT(PrecacheModel("sprites/muzzleflash1.spr"));
	WRITE_BYTE(5);
	WRITE_BYTE(200);
	MESSAGE_END();

	// RE-bestaetigt (2026-09-06, FUN_100a0170 komplett frisch decompiliert):
	// die Chassis-"MG" feuert tatsaechlich ein echtes, schnelles Projektil
	// (1800 u/s entlang der Rohrachse, exakter Retail-Konstantenwert) mit
	// CVehicleTankShell::ShellTouch als Touch-Callback - also mit voller
	// Explosions-Optik am Einschlagpunkt. Die fruehere Einstufung "rein
	// kosmetisch, kein Projektil" war falsch (basierte auf FUN_1009f000
	// allein, ohne die von dort aufgerufene FUN_100a0170 zu decompilieren).
	// Bestaetigt bleibt aber: dieser gepoolte Objektpfad ruft nie
	// CVehicleTankShell::Spawn() auf (nur den rohen Basis-Konstruktor plus
	// manuelle Feldzuweisungen), wodurch pev->dmg dort niemals auf 80
	// gesetzt wird - das Geschoss explodiert sichtbar, richtet aber mangels
	// initialisiertem pev->dmg keinen Schaden an. Reproduziert hier durch
	// ein echtes vehicle_tank_shell mit explizit auf 0 gesetztem pev->dmg.
	UTIL_MakeVectors(m_pBarrel->pev->angles);

	// Retail 0x1009f1f0: PlaybackEvent mit Flags 2 am Muendungspunkt und in
	// Rohrachse, direkt vor dem Schuss; danach Kampfschall
	// (FUN_10051b60 = InsertSound, Radius 2048, 0.1 s).
	PLAYBACK_EVENT_FULL(2, edict(), m_usTankMG, 0.0f,
		m_pBarrel->pev->origin, m_pBarrel->pev->angles, 0.0f, 0.0f, 0, 0, 0, 0);
	CSoundEnt::InsertSound(bits_SOUND_COMBAT, m_pBarrel->pev->origin, 2048, 0.1f);

	// Xash3D blockiert MOVETYPE_FLY bereits am eigenen SOLID_BSP-Rohr,
	// wenn das Projektil exakt in dessen Brush-Ursprung startet (Retail:
	// Rohr-Ursprung). 72 Units entlang der Rohrachse sind ausserhalb des
	// ca. 60 Units langen Rohr-Brushes und des Turms, aber noch innerhalb
	// der Panzerhuelle; verhindert Selbstblockade ohne Retail-Ursprung zu
	// veraendern.
	Vector vecShellOrigin = m_pBarrel->pev->origin + gpGlobals->v_forward * 72.0f;
	CBaseEntity* pRound = CBaseEntity::Create("vehicle_tank_shell", vecShellOrigin, m_pBarrel->pev->angles, edict());
	if (pRound)
	{
		pRound->pev->movetype = MOVETYPE_FLY; // direct-fire round, not the lobbed main-cannon arc
		pRound->pev->gravity = 0;
		pRound->pev->velocity = gpGlobals->v_forward * 1800;
		pRound->pev->dmg = 0;
	}

	UTIL_ScreenShake(pev->origin, 30.0, 175.0, 0.75, 600.0);
}

void CVehicleTank::FireRocket()
{
	if (m_flNextRocketFire > gpGlobals->time)
		return;
	m_flNextRocketFire = gpGlobals->time + 1.5;
	DBG_LOG("TANK %d FireRocket driver=%d", ENTINDEX(edict()), m_pDriver ? ENTINDEX(m_pDriver->edict()) : 0);

	UTIL_MakeVectors(m_pBarrel->pev->angles);
	Vector vecSrc = m_pBarrel->pev->origin + gpGlobals->v_forward * 32 + Vector(0, 0, 16);

	CBaseEntity* pRocket = CBaseEntity::Create("vehicle_tank_rocket", vecSrc, m_pBarrel->pev->angles, edict());
	if (pRocket)
		pRocket->pev->velocity = gpGlobals->v_forward * 500;
}

// RE-bestaetigt (FUN_1009f1f0, siehe findings/entities/tank_vehicle_system.md
// Nachtrag 2026-09-06): eine dritte Waffe - automatisch zielender
// Hitscan-Treffer entlang der Rohrachse, ausgeloest per IN_DUCK statt eines
// eigenen Feuerknopfs. Retail-Parameter: Reichweite 8192, Streuung ~2 Grad,
// Schaden 50 pro Treffer. Munitionstyp/Tracer-Frequenz-Feinheiten des
// Original-FireBullets-Aufrufs nicht bis zur letzten Konstante aufgeloest
// (Ghidra-Typinferenz unzuverlaessig bei diesem Aufruf, siehe Turret-Shoot()-
// Praezedenzfall) - BULLET_MONSTER_12MM/Cooldown 0.1s als plausible
// Naeherung uebernommen (deckt sich mit dem im Original beobachteten
// 0.1s-Wiederholungsintervall dieses Codezweigs).
void CVehicleTank::FireAutoCannon()
{
	if (m_flNextAutoCannonFire > gpGlobals->time)
		return;
	m_flNextAutoCannonFire = gpGlobals->time + 0.1;

	pev->effects |= EF_MUZZLEFLASH;

	// Retail FUN_1009f1f0: feuert aus dem CHASSIS (m_pBody, +0x2a0),
	// nicht aus dem Turm/Rohr. Liest die Body-Winkel, addiert 4.0 Grad
	// Pitch, bildet vecSrc = Body-Origin + forward*32 + up*16 und die
	// Schussrichtung (forward*2048 - up*16) normalisiert; Streuung
	// (0.0349)^3, Reichweite 8192, Schaden 50, Bullet-Typ 2.
	int iAttachment;
	if (m_iAutoCannonSide == 0)
	{
		iAttachment = 3;
		m_iAutoCannonSide = 1;
	}
	else
	{
		iAttachment = 2;
		m_iAutoCannonSide = 0;
	}
	Vector vecSrc = m_pBody->pev->origin;
	Vector vecAttachAngles;
	GetAttachment(iAttachment, vecSrc, vecAttachAngles);

	Vector vecAngles = m_pBody->pev->angles;
	vecAngles.x += 4.0f;
	UTIL_MakeVectors(vecAngles);
	vecSrc = vecSrc + gpGlobals->v_forward * 32.0f;
	Vector vecDir = (gpGlobals->v_forward * 2048.0f - gpGlobals->v_up * 16.0f).Normalize();

	FireBullets(1, vecSrc, vecDir, Vector(0.0349f, 0.0349f, 0.0349f), 8192, BULLET_MONSTER_12MM, 2, 50);
	ALERT(at_aiconsole, "[tank] autocannon shot attach=%d org=(%.0f %.0f %.0f)\n", iAttachment, vecSrc.x, vecSrc.y, vecSrc.z);
}

//=========================================================
// vehicle_tank_shell / vehicle_tank_rocket - the two projectile types,
// only ever created at runtime (never map-placed). Both re-verified
// against a fresh decompile of ShellTouch/RocketTouch/OrientThink/
// ShellSmokeThink/TankIgniteThink/RocketThink (2026-09-06).
//=========================================================
class CVehicleTankShell : public CBaseEntity
{
public:
	int m_iExplosionSprite = 0; // Retail global 0x10142cae = sprites/tank1.spr
	void Spawn() override;
	void Precache() override;
	void EXPORT ShellTouch(CBaseEntity* pOther);
	// RE-bestaetigt (OrientThink @0x100a0a30): waehrend des Flugs alle 0.1s
	// entlang der aktuellen Geschwindigkeit ausgerichtet (Wurfparabel-Nicken),
	// und selbst-entfernt wenn ausserhalb der Weltgrenzen (+-4096) - vorher
	// gar nicht reproduziert (Shell hatte kein Think).
	void EXPORT OrientThink();
	// RE-bestaetigt (ShellSmokeThink @0x100a0b00): nach dem Einschlag ein
	// animiertes Rauch-Sprite am Treffpunkt, danach entfernt sich die Shell
	// selbst - vorher entfernte sich die Shell sofort ohne Rauchpuff.
	void EXPORT ShellSmokeThink();
};
LINK_ENTITY_TO_CLASS(vehicle_tank_shell, CVehicleTankShell);

void CVehicleTankShell::Precache()
{
	PrecacheModel("models/artillary.mdl"); // sic - authentic typo in the original asset
	PrecacheModel("sprites/dmlsmoke.spr");
	PrecacheModel("sprites/part2.spr");
	m_iExplosionSprite = PrecacheModel("sprites/tank1.spr");
	PrecacheSound("weapons/rocket1.wav");
	PrecacheSound("tank/firering.wav");
}

void CVehicleTankShell::Spawn()
{
	Precache();
	pev->classname = MAKE_STRING("vehicle_tank_shell");
	SET_MODEL(ENT(pev), "models/artillary.mdl");
	UTIL_SetSize(pev, Vector(-4, -4, -4), Vector(4, 4, 4));
	pev->solid = SOLID_BBOX;
	pev->movetype = MOVETYPE_TOSS;
	pev->gravity = 0.6;
	// RE-bestaetigt (2026-09-06, FUN_1000e4d0/FUN_1000e140): der Schaden wird
	// in Retail aus dem projektil-eigenen pev->dmg gelesen, nicht aus einer
	// Literal-Konstante im Touch-Handler - hier als Spawn()-Default gesetzt.
	pev->dmg = 80;
	SetTouch(&CVehicleTankShell::ShellTouch);
	SetThink(&CVehicleTankShell::OrientThink);
	pev->nextthink = gpGlobals->time + 0.1;

	// Retail Spawn: spielt weapons/rocket1.wav UND tank/firering.wav und
	// erzeugt einen dynamischen Lichtblitz (siehe tank_vehicle_system.md).
	MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pev->origin);
	WRITE_BYTE(TE_DLIGHT);
	WRITE_COORD(pev->origin.x);
	WRITE_COORD(pev->origin.y);
	WRITE_COORD(pev->origin.z);
	WRITE_BYTE(20);   // radius / 10
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(5); // life / 10
	WRITE_BYTE(0); // decay
	MESSAGE_END();
	EMIT_SOUND_DYN(ENT(pev), CHAN_ITEM, "weapons/rocket1.wav", 1.0, ATTN_NORM, 0, 100);
	EMIT_SOUND_DYN(ENT(pev), CHAN_WEAPON, "tank/firering.wav", 1.0, ATTN_NORM, 0, 100);
}

void CVehicleTankShell::OrientThink()
{
	// RE-bestaetigt: Weltgrenzen-Check (+-4096 je Achse), sonst Selbstentfernung.
	if (pev->origin.x < -4096 || pev->origin.x > 4096 ||
		pev->origin.y < -4096 || pev->origin.y > 4096 ||
		pev->origin.z < -4096 || pev->origin.z > 4096)
	{
		UTIL_Remove(this);
		return;
	}

	pev->nextthink = gpGlobals->time + 0.1;
	pev->angles = UTIL_VecToAngles(pev->velocity);
}

void CVehicleTankShell::ShellTouch(CBaseEntity* pOther)
{
	// Retail ShellTouch (0x100a0460): Treffer auf Turm/Rohr (auch fremder
	// Panzer) werden ignoriert.
	if (FClassnameIs(pOther->pev, "vehicle_tank_turret") || FClassnameIs(pOther->pev, "vehicle_tank_barrel"))
		return;
	if (IgnoreOwnTankTarget(pOther, pev))
		return;
	// Retail: PointContents==CONTENTS_SKY (-6) -> stiller Selbstabbau.
	if (UTIL_PointContents(pev->origin) == CONTENTS_SKY)
	{
		UTIL_Remove(this);
		return;
	}
	ALERT(at_aiconsole, "[tank] shell hit %s\n", pOther ? STRING(pOther->pev->classname) : "(null)");
	EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "weapons/rocket1.wav", 1.0f, ATTN_NORM, 0, 100);
	// Nutzerwunsch/Abweichung wie bei DML-Rakete und Cluster: Wandpuff +
	// Scorch-Decals am Einschlag statt nur der nackten Explosions-Message.
	UTIL_ProjectileWallPuff(this, "{scorch1");
	// Retail: TE_EXPLOSION mit tank1.spr, scale=75 (0x4b), framerate=20
	// (0x14), flags=TE_EXPLFLAG_NOPARTICLES (8).
	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
	WRITE_BYTE(TE_EXPLOSION);
	WRITE_COORD(pev->origin.x);
	WRITE_COORD(pev->origin.y);
	WRITE_COORD(pev->origin.z);
	WRITE_SHORT(m_iExplosionSprite ? m_iExplosionSprite : g_sModelIndexFireball);
	WRITE_BYTE(75);
	WRITE_BYTE(20);
	WRITE_BYTE(TE_EXPLFLAG_NOPARTICLES);
	MESSAGE_END();
	CSoundEnt::InsertSound(bits_SOUND_COMBAT, pev->origin, 2048, 3.0f);
	// Nachtrag 2026-09-06 (Nutzerwunsch: Erschuetterung+Lichtblitz bei
	// jeder Explosion, siehe util.h/UTIL_ExplosionEffects). Kein RE-Fund
	// - ergaenzt zusaetzlich zu den bereits sorgfaeltig RE-bestaetigten
	// Effekten unten, nicht anstelle davon.
	UTIL_ExplosionEffects(pev->origin, pev->dmg * 2.5f);

	if (pev->dmg > 0)
		// RE-bestaetigt: FUN_1000e4d0 ist bytegleich zu SDK-CBaseMonster::
		// RadiusDamage(pevInflictor, pevAttacker, flDamage, ...), das den
		// Radius intern als flDamage*2.5 berechnet (combat.cpp:1111) - kein
		// unabhaengiger Radius-Wert.
		RadiusDamage(pev->origin, pev, VARS(pev->owner), pev->dmg, pev->dmg * 2.5, CLASS_NONE, DMG_BLAST);

	pev->solid = SOLID_NOT;
	pev->movetype = MOVETYPE_NONE;
	pev->velocity = g_vecZero;
	pev->effects |= EF_NODRAW;
	SetTouch(nullptr);
	SetThink(&CVehicleTankShell::ShellSmokeThink);
	pev->nextthink = gpGlobals->time + 0.3f;
}

void CVehicleTankShell::ShellSmokeThink()
{
	// Retail ShellSmokeThink (0x100a0b00): sprites/part2.spr, scale 7,
	// framerate 20, AnimateUntilDead, z+16.
	CSprite* pSmoke = CSprite::SpriteCreate("sprites/part2.spr", pev->origin, true);
	if (pSmoke)
	{
		pSmoke->SetScale(7.0);
		pSmoke->pev->framerate = 20.0f;
		pSmoke->SetTransparency(kRenderTransAlpha, 255, 255, 255, 255, kRenderFxNoDissipation);
		pSmoke->AnimateAndDie(20.0);
		pSmoke->pev->origin.z += 16;
	}
	UTIL_Remove(this);
}

class CVehicleTankRocket : public CGrenade
{
public:
	void Spawn() override;
	void Precache() override;
	void EXPORT TankIgniteThink();
	void EXPORT RocketThink();
	void EXPORT RocketTouch(CBaseEntity* pOther);

		CSprite* m_pFlame = nullptr;
		CSprite* m_pSmokeRing = nullptr;
		int m_iTrailFire = 0;
		int m_iTrailWhite = 0;
		int m_iExplosionSprite = 0;
		int m_iSmokeRingModel = 0;
	void EXPORT RocketSmokeThink();
};
LINK_ENTITY_TO_CLASS(vehicle_tank_rocket, CVehicleTankRocket);

void CVehicleTankRocket::Precache()
{
	// Retail Precache (FUN_100a1030): dmlrocket, firebeam, white2,
	// explosion4, smokering, flame, part2 sowie explode4/flameburst/firering.
	PrecacheModel("models/dmlrocket.mdl");
	PrecacheModel("sprites/smoke.spr");
	PrecacheModel("sprites/part2.spr");
	m_iTrailFire = PrecacheModel("sprites/firebeam.spr");
	m_iTrailWhite = PrecacheModel("sprites/white2.spr");
	m_iExplosionSprite = PrecacheModel("sprites/explosion4.spr");
	m_iSmokeRingModel = PrecacheModel("sprites/smokering.spr");
	PrecacheModel("sprites/flame.spr");
	PrecacheSound("tank/firering.wav");
	PrecacheSound("ambience/flameburst1.wav");
	PrecacheSound("weapons/explode4.wav");
}

void CVehicleTankRocket::Spawn()
{
	Precache();
	pev->classname = MAKE_STRING("vehicle_tank_rocket");
	SET_MODEL(ENT(pev), "models/dmlrocket.mdl");
	UTIL_SetSize(pev, Vector(-4, -4, -4), Vector(4, 4, 4));
	pev->solid = SOLID_BBOX;
	pev->movetype = MOVETYPE_FLY;
	// RE-bestaetigt (2026-09-06, FUN_1000e4d0/FUN_1000e140): siehe
	// CVehicleTankShell::Spawn's Kommentar - Schaden kommt aus pev->dmg.
	pev->dmg = 100;
	SetTouch(&CVehicleTankRocket::RocketTouch);
	// RE-bestaetigt (TankIgniteThink @0x100a1520): die Rakete startet mit
	// einem Zuend-/Feuerstoss-Effekt (TE-Nachricht + "ambience/
	// flameburst1.wav" + EF_LIGHT/0x40-Leuchtspur-Flag) und wechselt erst
	// danach in den eigentlichen Flug-/Lenk-Zustand RocketThink - vorher
	// startete die Reimplementierung direkt im Flugzustand ohne diesen
	// Zuend-Effekt.
	SetThink(&CVehicleTankRocket::TankIgniteThink);
	pev->nextthink = gpGlobals->time + 0.1;

	EMIT_SOUND_DYN(ENT(pev), CHAN_WEAPON, "tank/firering.wav", 1.0, ATTN_NORM, 0, 100);

	// Retail Spawn (FUN_100a1160): zwei TE_BEAMFOLLOW-Leuchtspuren
	// (firebeam 20 Leben/5 Breite, gelb; white2 9 Leben/1 Breite, weiss)
	// plus angehaengte Flammen-Sprite (sprites/flame.spr, kRenderTransAdd,
	// weiss, framerate 15, scale 1, MOVETYPE_FOLLOW am Raketen-edict).
	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
	WRITE_BYTE(TE_BEAMFOLLOW);
	WRITE_SHORT(entindex());
	WRITE_SHORT(m_iTrailFire);
	WRITE_BYTE(20);
	WRITE_BYTE(5);
	WRITE_BYTE(224);
	WRITE_BYTE(224);
	WRITE_BYTE(100);
	WRITE_BYTE(255);
	MESSAGE_END();

	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
	WRITE_BYTE(TE_BEAMFOLLOW);
	WRITE_SHORT(entindex());
	WRITE_SHORT(m_iTrailWhite);
	WRITE_BYTE(9);
	WRITE_BYTE(1);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(150);
	MESSAGE_END();

	m_pFlame = CSprite::SpriteCreate("sprites/flame.spr", pev->origin, true);
	if (m_pFlame)
	{
		m_pFlame->SetTransparency(kRenderTransAdd, 255, 255, 255, 255, kRenderFxNoDissipation);
		m_pFlame->pev->framerate = 15.0f;
		m_pFlame->pev->scale = 1.0f;
		m_pFlame->pev->skin = ENTINDEX(edict());
		m_pFlame->pev->body = 0;
		m_pFlame->pev->aiment = edict();
		m_pFlame->pev->movetype = MOVETYPE_FOLLOW;
		m_pFlame->pev->solid = SOLID_NOT;
	}
}

void CVehicleTankRocket::TankIgniteThink()
{
	// Retail TankIgniteThink (0x100a1520): TE_BEAMFOLLOW (firebeam, weiss,
	// 20 Leben, 5 Breite), MOVETYPE_FLY, EF_LIGHT, flameburst1.
	MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pev->origin);
	WRITE_BYTE(TE_BEAMFOLLOW);
	WRITE_SHORT(entindex());
	WRITE_SHORT(m_iTrailFire);
	WRITE_BYTE(20);
	WRITE_BYTE(5);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	MESSAGE_END();

	pev->movetype = MOVETYPE_FLY;
	pev->effects |= EF_LIGHT;
	EMIT_SOUND_DYN(ENT(pev), CHAN_WEAPON, "ambience/flameburst1.wav", 1.0, ATTN_NORM, 0, 100);

	SetThink(&CVehicleTankRocket::RocketThink);
	pev->nextthink = gpGlobals->time + 0.1;
}

void CVehicleTankRocket::RocketThink()
{
	pev->nextthink = gpGlobals->time + 0.1;


	// RE-bestaetigt: Weltgrenzen-Check (+-4096 je Achse), sonst Selbstentfernung.
	if (pev->origin.x < -4096 || pev->origin.x > 4096 ||
		pev->origin.y < -4096 || pev->origin.y > 4096 ||
		pev->origin.z < -4096 || pev->origin.z > 4096)
	{
		if (m_pFlame) { UTIL_Remove(m_pFlame); m_pFlame = nullptr; }
		UTIL_Remove(this);
		return;
	}

	// RE-bestaetigt (echte Zielsuche, nicht die bisher reproduzierte reine
	// Geradeausflug-Naeherung): CBaseMonster::Look(700) + BestVisibleEnemy()
	// zum (Neu-)Erwerb eines Ziels, dann ein geschwindigkeitsbegrenztes
	// Nachlenken (Kappung bei 20 Grad/Tick laut Retail-Konstante) statt
	// direktem Snap auf die Zielrichtung.
	if (!m_hEnemy || !m_hEnemy->IsAlive())
	{
		Look(700);
		m_hEnemy = BestVisibleEnemy();
	}

	if (m_hEnemy)
	{
		Vector vecToTarget = (m_hEnemy->BodyTarget(pev->origin) - pev->origin).Normalize();
		float flSpeed = pev->velocity.Length();
		Vector vecCurDir = pev->velocity.Normalize();

		float flDot = DotProduct(vecCurDir, vecToTarget);
		flDot = V_min(1.0f, V_max(-1.0f, flDot));
		float flAngleDiff = acos(flDot) * (180.0f / 3.14159265f);

		Vector vecNewDir;
		constexpr float MAX_TURN_DEGREES = 20.0f; // RE-bestaetigt: _DAT_100ebf30
		if (flAngleDiff > MAX_TURN_DEGREES)
		{
			float flFrac = MAX_TURN_DEGREES / flAngleDiff;
			vecNewDir = (vecCurDir * (1.0f - flFrac) + vecToTarget * flFrac).Normalize();
		}
		else
		{
			vecNewDir = vecToTarget;
		}

		pev->velocity = vecNewDir * flSpeed;
	}

	pev->angles = UTIL_VecToAngles(pev->velocity);

	// RE-bestaetigt (RocketSmokeThink @0x100a1ec0): eine kontinuierliche
	// Rauchfahne waehrend des Flugs (Retail: ein einzelnes, stetig
	// wachsendes Sprite, das bei Erreichen einer Groessenschwelle entfernt
	// und neu erzeugt wird). Vereinfacht hier auf eine Kette einzelner,
	// selbst-verblassender Rauchpuffs (CSprite::Expand()) pro Tick statt
	// eines einzelnen wachsend-zurueckgesetzten Objekts - der genaue
	// Dispatch-Mechanismus, der RocketSmokeThink neben RocketThink
	// anstoesst, wurde nicht aufgeloest (siehe Findings-Datei).
	CSprite* pPuff = CSprite::SpriteCreate("sprites/smoke.spr", pev->origin, false);
	if (pPuff)
	{
		pPuff->SetTransparency(kRenderTransAlpha, 200, 200, 200, 150, kRenderFxNoDissipation);
		pPuff->SetScale(1.0);
		pPuff->pev->movetype = MOVETYPE_NONE;
		pPuff->Expand(4.0, 30.0);
	}
}

void CVehicleTankRocket::RocketSmokeThink()
{
	// Retail RocketSmokeThink (0x100a1ec0): ein einzelnes smokering-Sprite
	// waechst in 0.1-s-Schritten um 0.2 (Start 0.2) bis >3.0 und entfernt
	// dann Sprite und Rakete.
	if (!m_pSmokeRing)
	{
		m_pSmokeRing = CSprite::SpriteCreate("sprites/smokering.spr", pev->origin, false);
		if (m_pSmokeRing)
		{
			m_pSmokeRing->SetScale(0.2f);
			m_pSmokeRing->SetTransparency(kRenderTransAlpha, 255, 255, 255, 255, kRenderFxNoDissipation);
			m_pSmokeRing->pev->framerate = 10.0f;
			UTIL_SetOrigin(m_pSmokeRing->pev, pev->origin);
		}
	}
	else
	{
		m_pSmokeRing->pev->scale += 0.2f;
	}
	pev->nextthink = gpGlobals->time + 0.1f;
	if (m_pSmokeRing && m_pSmokeRing->pev->scale > 3.0f)
	{
		UTIL_Remove(m_pSmokeRing);
		m_pSmokeRing = nullptr;
		UTIL_Remove(this);
	}
}

void CVehicleTankRocket::RocketTouch(CBaseEntity* pOther)
{
	if (FClassnameIs(pOther->pev, "vehicle_tank_turret") || FClassnameIs(pOther->pev, "vehicle_tank_barrel"))
		return;
	if (IgnoreOwnTankTarget(pOther, pev))
		return;
	// Retail RocketTouch (0x100a1610): CONTENTS_SKY -> Flame/Smoke entfernen,
	// stiller SUB_Remove.
	if (UTIL_PointContents(pev->origin) == CONTENTS_SKY)
	{
		if (m_pFlame) { UTIL_Remove(m_pFlame); m_pFlame = nullptr; }
		UTIL_Remove(this);
		return;
	}
	ALERT(at_aiconsole, "[tank] rocket hit %s\n", pOther ? STRING(pOther->pev->classname) : "(null)");
	if (m_pFlame) { UTIL_Remove(m_pFlame); m_pFlame = nullptr; }
	EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "weapons/rocket1.wav", 1.0f, ATTN_NORM, 0, 100);
	UTIL_ProjectileWallPuff(this, "{scorch1");
	// Retail: TE_EXPLOSION mit explosion4.spr, scale=60 (0x3c), framerate=15
	// (0xf), flags=TE_EXPLFLAG_NOPARTICLES (8).
	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
	WRITE_BYTE(TE_EXPLOSION);
	WRITE_COORD(pev->origin.x);
	WRITE_COORD(pev->origin.y);
	WRITE_COORD(pev->origin.z);
	WRITE_SHORT(m_iExplosionSprite ? m_iExplosionSprite : g_sModelIndexFireball);
	WRITE_BYTE(60);
	WRITE_BYTE(15);
	WRITE_BYTE(TE_EXPLFLAG_NOPARTICLES);
	MESSAGE_END();
	// Retail RocketTouch setzt direkt am Einschlag eine animierte Rauch-
	// Sprite-Entity (zusaetzlich zum Flugschweif); Port hatte nur TE_EXPLOSION.
	CSprite* pSmoke = CSprite::SpriteCreate("sprites/part2.spr", pev->origin, true);
	if (pSmoke)
	{
		pSmoke->SetScale(7.0);
		pSmoke->pev->framerate = 10.0f;
		pSmoke->SetTransparency(kRenderTransAlpha, 255, 255, 255, 255, kRenderFxNoDissipation);
		pSmoke->AnimateAndDie(10.0);
		pSmoke->pev->origin.z += 16;
	}
	// Retail RocketTouch: CSoundEnt::InsertSound(bits_SOUND_COMBAT, origin,
	// 2048, 3.0) (FUN_10051b60(1, origin, 0x800, 3.0)).
	CSoundEnt::InsertSound(bits_SOUND_COMBAT, pev->origin, 2048, 3.0f);
	// Nachtrag 2026-09-06 (Nutzerwunsch: Erschuetterung+Lichtblitz bei
	// jeder Explosion, siehe util.h/UTIL_ExplosionEffects).
	UTIL_ExplosionEffects(pev->origin, pev->dmg * 2.5f);

	// Retail: 30 TE_USERTRACER-Streifen (life=10, color=5, length=10) in
	// zufaelligen Richtungen um den Einschlagpunkt (30-Schleife in
	// RocketTouch 0x100a1610).
	for (int i = 0; i < 30; ++i)
	{
		Vector vecDir = gpGlobals->v_up * RANDOM_FLOAT(-1.0f, 1.0f) +
			gpGlobals->v_right * RANDOM_FLOAT(-1.0f, 1.0f) +
			gpGlobals->v_forward * RANDOM_FLOAT(-1.0f, 1.0f);
		vecDir = vecDir.Normalize();
		Vector vecVel = vecDir * 500.0f;
		MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pev->origin);
		WRITE_BYTE(TE_USERTRACER);
		WRITE_COORD(pev->origin.x);
		WRITE_COORD(pev->origin.y);
		WRITE_COORD(pev->origin.z);
		WRITE_COORD(vecVel.x);
		WRITE_COORD(vecVel.y);
		WRITE_COORD(vecVel.z);
		WRITE_BYTE(10);
		WRITE_BYTE(5);
		WRITE_BYTE(10);
		MESSAGE_END();
	}
	// RE-bestaetigt: FUN_1000e4d0 ist bytegleich zu CBaseMonster::
	// RadiusDamage(pevInflictor, pevAttacker, flDamage, ...), das den
	// Radius intern als flDamage*2.5 berechnet - hier ueber die von
	// CGrenade/CBaseMonster geerbte 5-Parameter-Ueberladung genutzt statt
	// des freien ::RadiusDamage mit separatem Radius-Argument.
	CBaseMonster::RadiusDamage(pev, VARS(pev->owner), pev->dmg, CLASS_NONE, DMG_BLAST);
	// Retail: Effekte unsichtbar machen, velocity=0 und statt sofortigem
	// Remove in den RocketSmokeThink-Nachlauf (smokering 0.2 -> 3.0) wechseln.
	pev->effects |= EF_NODRAW;
	pev->velocity = g_vecZero;
	SetThink(&CVehicleTankRocket::RocketSmokeThink);
	pev->nextthink = gpGlobals->time;
}

//=========================================================
// trigger_tank / trigger_tankoutofgas / trigger_tankshell /
// trigger_tankeject - level-scripting triggers. All Touch-based except
// trigger_tankeject (Use-based). Spawn @0x1009fb50/0x1009fd00/
// 0x1009f940 share an identical pattern (solid=TRIGGER, non-solid to
// physics but touchable, model from the brush).
//=========================================================
class CVehicleTriggerTank : public CBaseEntity
{
public:
	void Spawn() override;
	void EXPORT TouchTank(CBaseEntity* pOther);
};
LINK_ENTITY_TO_CLASS(trigger_tank, CVehicleTriggerTank);

void CVehicleTriggerTank::Spawn()
{
	pev->classname = MAKE_STRING("trigger_tank");
	pev->solid = SOLID_TRIGGER;
	pev->movetype = MOVETYPE_PUSH;
	pev->effects |= EF_NODRAW;
	SET_MODEL(ENT(pev), STRING(pev->model));
	// Retail Spawn (frisch dekompiliert 2026-10-31): Groesse/Origin nach SET_MODEL neu setzen.
	UTIL_SetSize(pev, pev->mins, pev->maxs);
	UTIL_SetOrigin(pev, pev->origin);
	SetTouch(&CVehicleTriggerTank::TouchTank);
}

void CVehicleTriggerTank::TouchTank(CBaseEntity* pOther)
{
	// Retail TouchTank (0x1009fbf0): bei vehicle_tank auf den Fahrer
	// aufloesen, dann Classify()==2 (CLASS_PLAYER) und gueltigen
	// m_pVehicle-Handle des Spielers pruefen.
	if (FClassnameIs(pOther->pev, "vehicle_tank"))
	{
		pOther = static_cast<CVehicleTank*>(pOther)->GetDriver();
		if (!pOther)
			return;
	}
	if (!pOther->IsPlayer() || pOther->Classify() != 2)
		return;
	auto pPlayer = static_cast<CBasePlayer*>(pOther);
	if (pPlayer->m_pVehicle == nullptr)
		return;

	SUB_UseTargets(this, USE_TOGGLE, 0);
	UTIL_Remove(this);
}

class CVehicleTriggerTankGas : public CBaseEntity
{
public:
	void Spawn() override;
	void EXPORT TouchTank(CBaseEntity* pOther);
};
LINK_ENTITY_TO_CLASS(trigger_tankoutofgas, CVehicleTriggerTankGas);

void CVehicleTriggerTankGas::Spawn()
{
	pev->classname = MAKE_STRING("trigger_tankoutofgas");
	pev->solid = SOLID_TRIGGER;
	pev->movetype = MOVETYPE_PUSH;
	pev->effects |= EF_NODRAW;
	SET_MODEL(ENT(pev), STRING(pev->model));
	// Retail Spawn (frisch dekompiliert 2026-10-31): Groesse/Origin nach SET_MODEL neu setzen.
	UTIL_SetSize(pev, pev->mins, pev->maxs);
	UTIL_SetOrigin(pev, pev->origin);
	SetTouch(&CVehicleTriggerTankGas::TouchTank);
}

void CVehicleTriggerTankGas::TouchTank(CBaseEntity* pOther)
{
	if (FClassnameIs(pOther->pev, "vehicle_tank"))
	{
		pOther = static_cast<CVehicleTank*>(pOther)->GetDriver();
		if (!pOther)
			return;
	}
	if (!pOther->IsPlayer() || pOther->Classify() != 2)
		return;
	auto pDriver = static_cast<CBasePlayer*>(pOther);
	if (pDriver->m_pVehicle == nullptr)
		return;
	CVehicleTank* pTank = static_cast<CVehicleTank*>(static_cast<CBaseEntity*>(pDriver->m_pVehicle));

	pTank->m_iFuelState = 0;
	pTank->SendTankState(2);
	EMIT_SOUND_DYN(pOther->edict(), CHAN_STATIC, "tank/outofgas.wav", 1.0, ATTN_NORM, 0, 100);

	SUB_UseTargets(this, USE_TOGGLE, 0);
	UTIL_Remove(this);
}

class CVehicleTriggerTankShell : public CBaseEntity
{
public:
	void Spawn() override;
	void EXPORT TouchShell(CBaseEntity* pOther);
};
LINK_ENTITY_TO_CLASS(trigger_tankshell, CVehicleTriggerTankShell);

void CVehicleTriggerTankShell::Spawn()
{
	pev->classname = MAKE_STRING("trigger_tankshell");
	pev->solid = SOLID_TRIGGER;
	pev->movetype = MOVETYPE_PUSH;
	pev->effects |= EF_NODRAW;
	SET_MODEL(ENT(pev), STRING(pev->model));
	// Retail Spawn (frisch dekompiliert 2026-10-31): Groesse/Origin nach SET_MODEL neu setzen.
	UTIL_SetSize(pev, pev->mins, pev->maxs);
	UTIL_SetOrigin(pev, pev->origin);
	SetTouch(&CVehicleTriggerTankShell::TouchShell);
}

void CVehicleTriggerTankShell::TouchShell(CBaseEntity* pOther)
{
	// Retail TouchShell (0x1009f9e0): leitet den Einschlag an die Munition
	// weiter (ShellTouch bzw. RocketTouch) UND loest danach das Kartenziel
	// aus, bevor sich der Trigger entfernt.
	if (FClassnameIs(pOther->pev, "vehicle_tank_shell"))
		static_cast<CVehicleTankShell*>(pOther)->ShellTouch(this);
	else if (FClassnameIs(pOther->pev, "vehicle_tank_rocket"))
		static_cast<CVehicleTankRocket*>(pOther)->RocketTouch(this);
	else
		return;

	SUB_UseTargets(this, USE_TOGGLE, 0);
	UTIL_Remove(this);
}

class CVehicleTriggerEject : public CBaseEntity
{
public:
	void Spawn() override;
	bool KeyValue(KeyValueData* pkvd) override;
	void EXPORT UseEject(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value);

private:
	int m_iszTarget = 0;
};
LINK_ENTITY_TO_CLASS(trigger_tankeject, CVehicleTriggerEject);

bool CVehicleTriggerEject::KeyValue(KeyValueData* pkvd)
{
	if (FStrEq(pkvd->szKeyName, "target"))
	{
		m_iszTarget = ALLOC_STRING(pkvd->szValue);
		return true;
	}

	return CBaseEntity::KeyValue(pkvd);
}

void CVehicleTriggerEject::Spawn()
{
	pev->classname = MAKE_STRING("trigger_tankeject");
	SetUse(&CVehicleTriggerEject::UseEject);
}

void CVehicleTriggerEject::UseEject(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value)
{
	if (m_iszTarget == 0)
		return;

	CBaseEntity* pTarget = UTIL_FindEntityByTargetname(NULL, STRING(m_iszTarget));
	if (!pTarget || !FClassnameIs(pTarget->pev, "vehicle_tank"))
		return;

	((CVehicleTank*)pTarget)->Dismount();
}

void CVehicleTankBSP::Use(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value)
{
	CBaseEntity* pEnt = NULL;
	while ((pEnt = UTIL_FindEntityByClassname(pEnt, "vehicle_tank")) != NULL)
	{
		auto pTank = static_cast<CVehicleTank*>(pEnt);
		if (pTank->m_iVehicleID == m_iVehicleID)
		{
			ALERT(at_aiconsole, "[tank] bsp use id=%d\n", m_iVehicleID);
			pTank->Use(pActivator, pCaller, useType, value);
			return;
		}
	}
}

extern void DbgTankDismount(CBaseEntity* pTank)
{
	if (pTank && FClassnameIs(pTank->pev, "vehicle_tank"))
		static_cast<CVehicleTank*>(pTank)->Dismount();
}
