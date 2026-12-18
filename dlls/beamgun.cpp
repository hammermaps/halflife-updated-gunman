//=========================================================
// weapon_beamgun (Alias: weapon_polarisblade) - CBeamGun. First of the
// six points deferred during the map-driven pass (see
// findings/weapons/weapon_beamgun.md and
// [[project-weapon-beamgun-deferred]] memory) to be picked up.
//
// Decompiled fresh from gunman.dll this session: LINK-equivalent
// constructor sets classname "weapon_beamgun" always (even spawned as
// "weapon_polarisblade"), vtable @0x100fa100, Spawn @0x1007c040,
// Precache @0x1007c0c0, GetItemInfo @0x1007c3a0, Deploy @0x1007c1b0.
// Confirmed: weapon ID 0xe(14), world model "models/w_beam.mdl", ammo
// type "battery" (same resource as item_battery), iMaxAmmo1=100,
// iMaxClip=WEAPON_NOCLIP, slot 4 / position 0.
// iWeight=10, no secondary ammo type. Precache confirms
// "models/p_egon.mdl" and several "egon_*"-named sounds are reused
// UNCHANGED from stock Half-Life's Gluon Gun - this is a
// reskinned/renamed Egon Gun, matching this project's existing CEgon
// (dlls/egon.cpp, an unmodified stock-SDK class kept only as a
// reference template here, not linked to any Gunman classname and NOT
// altered by this file).
//
// CORRECTION (2026-09-05, later same-day pass): the initial version of
// this file claimed "PrimaryAttack never located" and put the
// ball_lightning spawn in SecondaryAttack. Both claims were wrong - a
// pre-existing findings doc (findings/weapons/primaryattack_
// breakthrough.md, Session 79/95, missed during the first pass because
// it lives outside weapon_beamgun.md) had already located and fully
// decompiled the real functions. Now fresh-decompiled again directly
// from gunman.dll to confirm:
//   CBeamGun::PrimaryAttack (0x1007c440): a real charge-up/continuous-
//     beam state machine - idle state plays "egon_windup2.wav" and
//     transitions to firing state; firing state calls a per-tick
//     helper (0x1007e4d0) every frame that fires the beam and advances
//     the 0-100 heat counter (+0xe8) on a deadline. Retail Spawn defaults
//     to +0xa4=3, +0xa8=2, +0xac=2; the default counter gains 2 per
//     0.1 s (single-player) or 0.16 s (multiplayer). At 100, Retail
//     enters an overheat state, plays "weapons/electro4.wav", and sets
//     the player's next-attack deadline to 5 s. The ball_lightning
//     branch is conditional on the high-voltage setting (+0xac>3) and
//     a random gate; it is not the default threshold behavior. Exact
//     self-damage call path remains unresolved.
//   CBeamGun::SecondaryAttack (0x1007c430) is NOT a ball_lightning
//     spawn - its body is a single call into the beam's own Slot-89
//     function (0x1007dc60), a purely cosmetic 7-way random spark-
//     discharge temp-entity burst (no CBaseEntity::Create/projectile
//     spawn at all), consistent with the precached "electro4.wav"/
//     "sprites/XSpark1.spr" assets.
// The server's default mode now follows these verified timers, heat
// increments, holster cooling, and five-second recovery. The custom
// selector values, exact delayed self-damage consumer, and conditional
// high-voltage ball_lightning branch remain open. The continuous beam
// damage trace and the SecondaryAttack tracer targeting still contain
// separate approximations. The "Long/Medium/Short range"/"Power"
// configuration keyvalues and the "Chain" lightning-form remain
// unresolved.
//
// CORRECTION (2026-09-05, later pass): the "SecondaryAttack is purely
// cosmetic" claim above was itself incomplete. Fresh decompile of the
// spark-discharge call chain (`FUN_1007c7c0` -> `FUN_1007d110`) shows
// `FUN_1007d110` does the cosmetic beam-draw tempentity AND, gated by
// a singleplayer-only condition (`FUN_1007bfc0`: true only if a
// specific pev->effects bit is set on the beamgun AND a float field
// exceeds a threshold - approximated here as "player has a living
// enemy in front of them", the project's established lock-on
// simplification pattern), fires **three "tracer" entities** in a
// loop (`FUN_1007e090`, confirmed via string xref to spawn classname
// "tracer" = `CLightningTracer`, implemented below) with a cooldown
// timer. This resolves findings/entities/code_annahme_final_batch.md's
// open "tracer"-vs-"lightning_bug" relationship question: they are
// two separate homing sub-projectile families - "tracer" from
// weapon_beamgun's SecondaryAttack, "lightning_bug" from
// ball_lightning's own flight (see cinematic2_misc.cpp). Reproduced
// here as: SecondaryAttack keeps the cosmetic spark burst always, and
// additionally fires 3 CLightningTracer bolts toward the nearest
// living enemy when one exists in range (shared
// FindLightningBugTarget() helper from cinematic2_misc.cpp), on a
// cooldown - the exact original cooldown/condition constants were not
// cleanly resolved from the decompile and are approximated.
//=========================================================

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "monsters.h"
#include "weapons.h"
#include "effects.h"
#include "saverestore.h"
#include "customentity.h"
#include "gamerules.h"
#include "UserMessages.h"

#define BEAMGUN_BEAM_SPRITE "sprites/xbeam1.spr"
#define BEAMGUN_FLARE_SPRITE "sprites/XSpark1.spr"

// Shared with cinematic2_misc.cpp's ball_lightning/lightning_bug
// implementation - see its definition there for the simplification
// rationale.
extern CBaseEntity* FindLightningBugTarget(CBaseEntity* pOwner, const Vector& vecOrigin);

//=========================================================
// tracer - CLightningTracer. Homing bolt fired 3x by weapon_beamgun's
// SecondaryAttack (see file header). Reuses the same simplified
// homing pattern as CLightningBug/CDmlRocket::TrackTarget.
//=========================================================
class CLightningTracer : public CGrenade
{
public:
	void Spawn() override;
	void Precache() override;
	void EXPORT TrackTarget();
	void EXPORT TrackTouch(CBaseEntity* pOther);
};
LINK_ENTITY_TO_CLASS(tracer, CLightningTracer);

void CLightningTracer::Precache()
{
	PrecacheModel(BEAMGUN_FLARE_SPRITE);
}

void CLightningTracer::Spawn()
{
	Precache();
	pev->classname = MAKE_STRING("tracer");
	pev->solid = SOLID_BBOX;
	pev->movetype = MOVETYPE_FLY;
	pev->rendermode = kRenderTransAdd;
	pev->renderamt = 160;
	pev->scale = 0.3;
	SET_MODEL(ENT(pev), BEAMGUN_FLARE_SPRITE);
	UTIL_SetSize(pev, Vector(-1, -1, -1), Vector(1, 1, 1));
	pev->dmg = 10; // approximated, exact value not decompiled

	SetTouch(&CLightningTracer::TrackTouch);
	SetThink(&CLightningTracer::TrackTarget);
	pev->nextthink = gpGlobals->time + 0.1;
	pev->dmgtime = gpGlobals->time + 3.0; // self-expiry, no original timing decompiled
}

void CLightningTracer::TrackTarget()
{
	if (gpGlobals->time >= pev->dmgtime)
	{
		UTIL_Remove(this);
		return;
	}
	pev->nextthink = gpGlobals->time + 0.1;

	if (!m_hEnemy || !m_hEnemy->IsAlive())
		return;

	Vector vecToTarget = (m_hEnemy->pev->origin - pev->origin).Normalize();
	float flSpeed = pev->velocity.Length();
	if (flSpeed < 1.0f)
		flSpeed = 500.0f;

	Vector vecNewDir = (pev->velocity.Normalize() * 0.8 + vecToTarget * 0.2).Normalize();
	pev->velocity = vecNewDir * flSpeed;
	pev->angles = UTIL_VecToAngles(pev->velocity);
}

void CLightningTracer::TrackTouch(CBaseEntity* pOther)
{
	// Abweichung vom Original (Nutzerwunsch 2026-11-08): Rauchwolke an der
	// Wandtrefferstelle der Blitzkugel.
	UTIL_ProjectileWallPuff(this, "{scorch1");

	if (pOther && pOther->pev->takedamage != DAMAGE_NO)
		pOther->TakeDamage(pev, pev, pev->dmg, DMG_SHOCK);

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
	WRITE_BYTE(TE_SPARKS);
	WRITE_COORD(pev->origin.x);
	WRITE_COORD(pev->origin.y);
	WRITE_COORD(pev->origin.z);
	MESSAGE_END();

	UTIL_Remove(this);
}

//=========================================================
// weapon_beamgun - CBeamGun.
//=========================================================
class CBeamGun : public CBasePlayerWeapon
{
public:
	void Spawn() override;
	void Precache() override;
	bool GetItemInfo(ItemInfo* p) override;
	bool Deploy() override;
	void AddToPlayer(CBasePlayer* pPlayer) override;
	void Holster() override;

	void PrimaryAttack() override;
	void SecondaryAttack() override;
	void WeaponIdle() override;
	void ApplyCustomSetting(char option, int value) override;
	bool UpdateClientData(CBasePlayer* pPlayer) override;
	bool Save(CSave& save) override;
	bool Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];
	bool ShouldWeaponIdle() override { return true; }

	bool UseDecrement() override
	{
#if defined(CLIENT_WEAPONS)
		return true;
#else
		return false;
#endif
	}

private:
	void EndAttack();
	void SparkDischarge();
	// Reichweite des Strahls aus der RANGE-Option (Retail +0xe4).
	int BeamReach() const;
	// Schaden je Treffer aus POWER/RANGE/VOLTAGE (Retail +0xc4).
	float BeamDamage() const;
	// Zweiter Schadenswert (Retail +0xc8, DMG_SHOCK * 0.5 je Treffer).
	float BeamOverheat() const;
	// Retail FUN_1007d5c0: 7 Lightning-Strahlen waehrend des RANGE-1/2-Fensters.
	void TaserVolley(const Vector& vecSrc, const Vector& vecAim);
	void SendHeatHud(CBasePlayer* pPlayer);
	// Retail CBeamGun::Deploy (0x1007c1b0) schickt nach DefaultDeploy und der
	// Vergabe der drei cust_-Items drei SliderX-Nachrichten (IDs 2/3/4), damit
	// das Beam-Panel im Client den aktuellen Stand zeigt.
	void SendCustomSliders();

	CBeam* m_pBeam = nullptr;
	float m_flAmmoUseTime = 0;
	float m_flHeat = 1; // Retail Spawn initializes +0xe8 to 1.
	float m_flNextHeatTick = 0; // Retail +0xec: active heat-increase deadline.
	float m_flNextHeatCool = 0; // Retail +0xf8: inventory-update cooling deadline.
	float m_flOverheatStart = 0; // Retail +0xf4.
	bool m_bOverheated = false; // Retail +0xf0.
	// Retail +0x144: Event-Handle fuer events/gw_minigunHeat.sc (CBeamGun::Precache,
	// 0x1007c189 im Umfeld; Feld belegt ueber 0x1007eaab/0x1007ec13/0x1007c338).
	unsigned short m_usHeat = 0;
	bool m_bHeatGlow = false; // Client-Glow aktuell an (nur fuer den Umschaltpunkt).
	float m_flNextTracerVolley = 0;
	float m_flTaserUntil = 0; // Retail +0x13c: bis hier laeuft der RANGE-1/2-Zweig.
	int m_iLightningSprite = 0; // Retail +0x124: sprites/beamlight2.spr (Taser-Volley).

	// Anpassungs-Zustand (Retail CBeamGun::Spawn: +0xa4=3, +0xa8=2, +0xac=2;
	// ApplyCustomSetting 0x1007e460: Option '1' -> +0xa4, '2' -> +0xa8,
	// '3' -> +0xac = Wert+1). Hier steht je Feld der 1-basierte Optionsindex,
	// den auch das Panel auswertet; Voltage ist damit (+0xac - 1).
	int m_iRange = 3;   // RANGE   (touch_tazer..long_beam)
	int m_iPower = 2;   // POWER   (low..highest)
	int m_iVoltage = 1; // LIGHTNING (beam/chain/ball/none)
	float m_flLastCustomAnim = -100.0f; // Retail +0x134: Drossel fuer Anpassungs-Animation (5 s)
};
LINK_ENTITY_TO_CLASS(weapon_beamgun, CBeamGun);
LINK_ENTITY_TO_CLASS(weapon_polarisblade, CBeamGun);

TYPEDESCRIPTION CBeamGun::m_SaveData[] =
	{
		DEFINE_FIELD(CBeamGun, m_pBeam, FIELD_CLASSPTR),
		DEFINE_FIELD(CBeamGun, m_flAmmoUseTime, FIELD_TIME),
		DEFINE_FIELD(CBeamGun, m_flHeat, FIELD_FLOAT),
		DEFINE_FIELD(CBeamGun, m_flNextHeatTick, FIELD_TIME),
		DEFINE_FIELD(CBeamGun, m_flNextHeatCool, FIELD_TIME),
		DEFINE_FIELD(CBeamGun, m_flOverheatStart, FIELD_TIME),
		DEFINE_FIELD(CBeamGun, m_bOverheated, FIELD_BOOLEAN),
		DEFINE_FIELD(CBeamGun, m_flNextTracerVolley, FIELD_TIME),
		DEFINE_FIELD(CBeamGun, m_flTaserUntil, FIELD_TIME),
		DEFINE_FIELD(CBeamGun, m_iLightningSprite, FIELD_INTEGER),
		DEFINE_FIELD(CBeamGun, m_iRange, FIELD_INTEGER),
		DEFINE_FIELD(CBeamGun, m_iPower, FIELD_INTEGER),
		DEFINE_FIELD(CBeamGun, m_iVoltage, FIELD_INTEGER),
	};

IMPLEMENT_SAVERESTORE(CBeamGun, CBasePlayerWeapon);

void CBeamGun::Spawn()
{
	pev->classname = MAKE_STRING("weapon_beamgun");
	m_flHeat = 1;
	m_iRange = 3;
	m_iPower = 2;
	m_iVoltage = 1;
	m_flNextHeatTick = 0;
	m_flNextHeatCool = 0;
	m_flOverheatStart = 0;
	m_flTaserUntil = 0;
	m_bOverheated = false;
	Precache();
	m_iId = WEAPON_BEAMGUN;
	SET_MODEL(ENT(pev), "models/w_beam.mdl");

	FallInit();
}

void CBeamGun::Precache()
{
	m_iLightningSprite = PrecacheModel("sprites/beamlight2.spr");
	PrecacheModel("models/w_beam.mdl");
	PrecacheModel("models/v_beam.mdl");
	PrecacheModel("models/p_egon.mdl");
	PrecacheSound("items/9mmclip1.wav");
	PrecacheSound("weapons/egon_off1.wav");
	PrecacheSound("weapons/egon_run3.wav");
	PrecacheSound("weapons/egon_windup2.wav");
	PrecacheSound("weapons/electro4.wav");
	PrecacheSound("weapons/overheat.wav");
	PrecacheModel(BEAMGUN_BEAM_SPRITE);
	PrecacheModel(BEAMGUN_FLARE_SPRITE);
	PrecacheModel("sprites/gorebot.spr");

	// Retail-Beleg (gunman.dll, CBeamGun::Precache): zusaetzlich lightning_bug,
	// sprites/xbeam1.spr + sprites/XSpark1.spr (oben als BEAMGUN_BEAM_SPRITE/
	// BEAMGUN_FLARE_SPRITE) und die Events gw_minigunHeat.sc sowie lightning.sc.
	UTIL_PrecacheOther("ball_lightning");
	UTIL_PrecacheOther("tracer");
	UTIL_PrecacheOther("lightning_bug");

	// Retail legt den Rueckgabewert von pfnPrecacheEvent in +0x144 ab; ohne das
	// Feld ist keine Wiedergabe moeglich.
	m_usHeat = (unsigned short)PrecacheEvent(1, "events/gw_minigunHeat.sc");
	PrecacheEvent(1, "events/lightning.sc");
}

bool CBeamGun::GetItemInfo(ItemInfo* p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "battery";
	p->iMaxAmmo1 = BATTERY_MAX_CARRY;
	p->pszAmmo2 = nullptr;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = 4;
	p->iPosition = 0;
	p->iId = m_iId = WEAPON_BEAMGUN;
	p->iFlags = 0;
	p->iWeight = 10;

	return true;
}

bool CBeamGun::Deploy()
{
	const bool bDeployed = DefaultDeploy("models/v_beam.mdl", "models/p_egon.mdl", 0, "egon");

	// Retail-Reihenfolge: DefaultDeploy, WeapPickup, cust_-Items, dann die drei
	// SliderX-Werte. Das Weglassen der Werte liess das Panel im Port dauerhaft
	// die erste Option zeigen (siehe findings/client/beam_dml_panel_port_2026_12_07.md).
	if (CVAR_GET_FLOAT("gm_info") > 0.0f)
		ALERT(at_console, "[beam] deploy ok=%d range=%d power=%d voltage=%d\n",
			bDeployed, m_iRange, m_iPower, m_iVoltage);

	if (bDeployed)
		SendCustomSliders();

	return bDeployed;
}

void CBeamGun::SendCustomSliders()
{
	if (!m_pPlayer)
		return;

	const struct { unsigned char iId; int iValue; } s_rgSliders[3] = {
		{ 2, m_iRange },
		{ 3, m_iPower },
		{ 4, m_iVoltage },
	};

	for (int i = 0; i < 3; ++i)
	{
		MESSAGE_BEGIN(MSG_ONE, gmsgSliderX, nullptr, m_pPlayer->pev);
		WRITE_BYTE(s_rgSliders[i].iId);
		WRITE_BYTE(s_rgSliders[i].iValue);
		MESSAGE_END();
	}
}

// Retail CBeamGun::ApplyCustomSetting (Vtable-Slot 68, 0x1007e460): '1' setzt
// +0xa4, '2' +0xa8 (als Float), '3' +0xac auf Wert+1; danach, hoechstens
// einmal alle 5 s (Feld +0x134), SendWeaponAnim(6, 0) (Vtable +0x150, Slot 84).
// Falsch als "Sound" notiert; frisch dekompiliert 2026-12-15: Animationsaufruf.
void CBeamGun::ApplyCustomSetting(char option, int value)
{
	if (value < 1 || value > 4)
		return;

	if (option == '1')
		m_iRange = value;
	else if (option == '2')
		m_iPower = value;
	else if (option == '3')
		m_iVoltage = value;

	if (gpGlobals->time - m_flLastCustomAnim > 5.0f)
	{
		m_flLastCustomAnim = gpGlobals->time;
		SendWeaponAnim(6, 0);
		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
			ALERT(at_console, UTIL_VarArgs("[beam] anpassung: option=%c wert=%d anim=6 t=%.2f\n",
				option, value, gpGlobals->time));
	}

	SendCustomSliders();
}

float CBeamGun::BeamOverheat() const
{
	// Retail +0xc8 = 4 * VOLTAGE (+55 bei RANGE 1, +100/+70 bei RANGE < 3,
	// +2 im Mehrspieler). Der Strahl ruft TraceAttack ein zweites Mal mit
	// `push 0x100` (DMG_SHOCK) und `[esi+0xc8] * 0.5` (Konstante 0x100e9388).
	float flOverheat = 4.0f * (float)m_iVoltage;
	if (m_iRange == 1)
		flOverheat += 55.0f;
	if (m_iRange < 3)
		flOverheat += g_pGameRules->IsMultiplayer() ? 70.0f : 100.0f;
	if (g_pGameRules->IsMultiplayer())
		flOverheat += 2.0f;

	if (flOverheat < 0.0f)
		flOverheat = 0.0f;
	return flOverheat;
}

float CBeamGun::BeamDamage() const
{
	// Retail FUN_1007e4d0: +0xc4 = 2.5 * POWER (+1.0 bei RANGE 3) ist der
	// Schaden des ersten TraceAttack (`push [esi+0xc4]`, `push 0x400` =
	// DMG_ENERGYBEAM, Vtable +0x28). Die Summe beider Werte hat die
	// Untergrenze 8.0, die +0xc4 dann uebernehmen muss.
	float flDamage = 2.5f * (float)m_iPower;
	if (m_iRange == 3)
		flDamage += 1.0f;

	const float flOverheat = BeamOverheat();

	if (flDamage < 0.0f)
		flDamage = 0.0f;
	if (flDamage + flOverheat < 8.0f)
		flDamage = 8.0f;

	return flDamage;
}

int CBeamGun::BeamReach() const
{
	// Retail 0x1007e4d0: switch auf +0xa4 schreibt +0xe4 = 100/200/880/8192,
	// sonst (18 - Option) * 100. +0xe4 ist die Laenge des Strahl-Endpunkts.
	switch (m_iRange)
	{
	case 1: return 100;
	case 2: return 200;
	case 3: return 880;
	case 4: return 8192;
	default: return (18 - m_iRange) * 100;
	}
}

void CBeamGun::TaserVolley(const Vector& vecSrc, const Vector& vecAim)
{
	// Retail FUN_1007d5c0 (RANGE 1/2, waehrend time < +0x13c): erzeugt
	// 7 Lightning-Strahlen zwischen Spieler-Entity und einem um +-0.2
	// gestreuten Zielpunkt; in Einzelspieler zusaetzlich einmal spark_shower.
	// Temp-Entity-Nachricht (0x1007d997..0x1007da61): MessageBegin(MSG_PAS,
	// SVC_TEMPENTITY, Ziel), WriteByte(TE_BEAMENTPOINT=1),
	// WriteShort(IndexOfEdict(pPlayer)+0x1000), Zielkoordinaten,
	// WriteShort(+0x124 = sprites/beamlight2.spr), 0,0 (Frame/Framerate),
	// 1 (life 0.1 s), 0x23 (width 3.5), 0x0f (noise 0.15), (255,255,128),
	// 200 (brightness), 0 (speed). Gestreute Richtung: r1/r2 = je zwei
	// RANDOM_FLOAT(-0.5,0.5) mit r1^2+r2^2 <= 1, dann * 0.2 auf v_right/v_up.
	if (!g_pGameRules->IsMultiplayer())
		Create("spark_shower", vecSrc, m_pPlayer->pev->v_angle, nullptr);

	if (CVAR_GET_FLOAT("gm_info") > 0.0f)
		ALERT(at_console, UTIL_VarArgs("[beam] tazer_volley: strahlen=7 sprite=%d reach=%d t=%.2f\n",
			m_iLightningSprite, BeamReach(), gpGlobals->time));

	for (int i = 0; i < 7; ++i)
	{
		float flRight, flUp;
		do
		{
			flRight = RANDOM_FLOAT(-0.5f, 0.5f) + RANDOM_FLOAT(-0.5f, 0.5f);
			flUp = RANDOM_FLOAT(-0.5f, 0.5f) + RANDOM_FLOAT(-0.5f, 0.5f);
		}
		while (1.0f < flRight * flRight + flUp * flUp);

		const Vector vecJitter = gpGlobals->v_up * (flUp * 0.2f)
			+ gpGlobals->v_right * (flRight * 0.2f);
		const Vector vecTaserDir = vecAim + vecJitter;
		// Retail FUN_1007d5c0: Trace-Start = vecSrc + v_right*4 (4.0 =
		// Konstante in 0x1007d9a9..; die Tempentity startet am Spieler-Index).
		const Vector vecTaserTraceSrc = vecSrc + gpGlobals->v_right * 4.0f;
		const Vector vecTaserEnd = vecTaserTraceSrc + vecTaserDir * (float)BeamReach();

		TraceResult tr;
		UTIL_TraceLine(vecTaserTraceSrc, vecTaserEnd, dont_ignore_monsters, m_pPlayer->edict(), &tr);

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, tr.vecEndPos);
		WRITE_BYTE(TE_BEAMENTPOINT);
		WRITE_SHORT(ENTINDEX(m_pPlayer->edict()) + 0x1000);
		WRITE_COORD(tr.vecEndPos.x);
		WRITE_COORD(tr.vecEndPos.y);
		WRITE_COORD(tr.vecEndPos.z);
		WRITE_SHORT(m_iLightningSprite);
		WRITE_BYTE(0);    // startframe
		WRITE_BYTE(0);    // framerate
		WRITE_BYTE(1);    // life (0.1 s)
		WRITE_BYTE(0x23); // width 3.5
		WRITE_BYTE(0x0f); // noise 0.15
		WRITE_BYTE(0xff); // r
		WRITE_BYTE(0xff); // g
		WRITE_BYTE(0x80); // b
		WRITE_BYTE(200);  // brightness
		WRITE_BYTE(0);    // speed
		MESSAGE_END();
	}
}

void CBeamGun::Holster()
{
	m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.5;
	EndAttack();
}

void CBeamGun::EndAttack()
{
	if (m_pBeam)
	{
		UTIL_Remove(m_pBeam);
		m_pBeam = nullptr;
	}
	STOP_SOUND(m_pPlayer->edict(), CHAN_WEAPON, "weapons/egon_run3.wav");
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 2.0;

	// Retail 0x1007c310 (Ende des Schusses): Heat-Glow aus —
	// PlaybackEvent(0, player, +0x144, 0, g_vecZero, g_vecZero, 0,0,0,0,
	//               bparam1 = 0, bparam2 = 1)  (bparam2 = 1 -> blaue Farbe)
	if (m_bHeatGlow)
	{
		float flZero[3] = {0.0f, 0.0f, 0.0f};
		PLAYBACK_EVENT_FULL(0, m_pPlayer->edict(), m_usHeat, 0.0,
			flZero, flZero, 0.0f, 0.0f, 0, 0, 0, 1);
		m_bHeatGlow = false;
	}
}

void CBeamGun::SendHeatHud(CBasePlayer* pPlayer)
{
	if (!pPlayer)
		return;

	MESSAGE_BEGIN(MSG_ONE, gmsgSliderX, nullptr, pPlayer->pev);
	WRITE_BYTE(WEAPON_BEAMGUN);
	WRITE_BYTE((int)m_flHeat);
	MESSAGE_END();
}

bool CBeamGun::UpdateClientData(CBasePlayer* pPlayer)
{
	// Retail slot 67 (FUN_1007db50) runs once for every inventory item.
	// While overheated, it holds the state for five seconds, then resumes
	// at heat 70. Otherwise it cools one point every 0.2 seconds, to 1.
	if (m_bOverheated)
	{
		if (gpGlobals->time - m_flOverheatStart >= 5.0f)
		{
			if (CVAR_GET_FLOAT("gm_info") > 1.0f)
				ALERT(at_console, UTIL_VarArgs("[beam] kuehlung_ende: t=%.2f dauer=%.2f hitze=%.0f\n",
					gpGlobals->time, gpGlobals->time - m_flOverheatStart, m_flHeat));
			m_bOverheated = false;
			m_flHeat = 70;

			// Hitze unter die 80er-Schwelle zurueck -> Glow aus (Gegenstueck
			// zum Einschalten in PrimaryAttack).
			if (m_bHeatGlow)
			{
				float flZero[3] = {0.0f, 0.0f, 0.0f};
				PLAYBACK_EVENT_FULL(0, pPlayer->edict(), m_usHeat, 0.0,
					flZero, flZero, 0.0f, 0.0f, 0, 0, 0, 1);
				m_bHeatGlow = false;
			}
		}
		SendHeatHud(pPlayer);
	}
	else if (gpGlobals->time > m_flNextHeatCool)
	{
		if (m_flHeat > 1.0f)
			m_flHeat = V_max(m_flHeat - 1.0f, 1.0f);
		m_flNextHeatCool = gpGlobals->time + 0.2f;

		if (pPlayer && pPlayer->m_pActiveItem == this)
			SendHeatHud(pPlayer);
	}

	return CBasePlayerWeapon::UpdateClientData(pPlayer);
}

void CBeamGun::PrimaryAttack()
{
	// Retail PrimaryAttack-Prolog (0x1007c44f..0x1007c498): ist der
	// RANGE-1/2-Zeitstempel +0x13c abgelaufen, wird der Schuss abgebrochen
	// und der Spieler 1.0 s gesperrt (player+0x224 = m_flNextAttack).
	if (m_flTaserUntil != 0.0f && gpGlobals->time > m_flTaserUntil)
	{
		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
			ALERT(at_console, UTIL_VarArgs("[beam] tazer_ende: t=%.2f\n", gpGlobals->time));
		m_flTaserUntil = 0.0f;
		m_pPlayer->m_flNextAttack = gpGlobals->time + 1.0f;
		return;
	}

	if (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
	{
		PlayEmptySound();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.25;
		return;
	}

	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
	// Retail PrimaryAttack 0x1007c440 holt den Strahlursprung ueber
	// Spieler-Vtable +0x1f8 = CBasePlayer::EyePosition (origin+view_ofs;
	// bestaetigt in findings/weapons/weapon_aicore.md) und die Blickrichtung
	// ueber GetAutoaimVector(0.08716 = AUTOAIM_5DEGREES).
	Vector vecSrc = m_pPlayer->EyePosition();
	Vector vecAiming = m_pPlayer->GetAutoaimVector(0.08716f);

	// Retail FUN_1007c7c0: POWER setzt in FUN_1007e4d0 die drei gleichen
	// Streuungskomponenten +0xb8..+0xc0 auf sin(0.5/2/3.5/5 Grad) (Switch
	// 0x1007e72c, Tabelle 0x1007ec98). Der Vektor wird mit zwei
	// RANDOM_FLOAT(-0.5, 0.5) multipliziert und VOR der Multiplikation mit
	// der Reichweite (+0xe4) auf die Richtung addiert — das ist also eine
	// echte Winkelstreuung (max. 0.5*sin(5 Grad) rad je Achse), kein
	// sub-unit-Endpunktversatz. Falsch war die fruehere Deutung aus
	// STATUS #941 (Jitter ohne Reichweitenfaktor gerechnet).
	static const float s_rgBeamSpread[4] = { 0.00873f, 0.03490f, 0.06105f, 0.08716f };
	int iSpreadIdx = m_iPower - 1;
	if (iSpreadIdx < 0) iSpreadIdx = 0;
	if (iSpreadIdx > 3) iSpreadIdx = 3;
	const float flBeamSpread = s_rgBeamSpread[iSpreadIdx];
	const float flJitterRight = RANDOM_FLOAT(-0.5f, 0.5f) * flBeamSpread;
	const float flJitterUp = RANDOM_FLOAT(-0.5f, 0.5f) * flBeamSpread;
	const Vector vecDir = vecAiming + gpGlobals->v_right * flJitterRight + gpGlobals->v_up * flJitterUp;

	// Retail FUN_1007c7c0 setzt den Strahl-Ursprung auf
	// GetGunPosition() + v_right*3.0 - v_up*8.0 (Faktoren aus
	// 0x1007c809/0x1007c864, gpGlobals 0x40 = v_right, 0x34 = v_up).
	// Abweichung (Nutzeranforderung 2026-12-15): der Strahl soll an der
	// WaffenSPITZE beginnen. v_beam.mdl hat genau ein Attachment (Index 0,
	// Bone 30 "Bone15", lokales org 0,0,0); die Restpose-Kette
	// (Bip01 R Hand -> Bone01 -> Bone14 -> Bone15) ergibt in Modellkoordinaten
	// (+X vorwaerts, +Y links, +Z oben) (108.29, -21.43, -20.39), also
	// 108.29 vor, 21.43 rechts, 20.39 unter dem Auge. Der Server kennt nur
	// Seed-Modell und Augenpunkt, deshalb fester View-Space-Versatz.
	const Vector vecBeamSrc = vecSrc
		+ gpGlobals->v_forward * 108.29f
		+ gpGlobals->v_right * 21.43f
		- gpGlobals->v_up * 20.39f;

	// Retail FUN_1007e4d0 baut den Strahl-Endpunkt aus +0xe4, und +0xe4 haengt
	// an der RANGE-Option (+0xa4) - frueher stand hier eine feste 1024.
	Vector vecEnd = vecSrc + vecDir * (float)BeamReach();

	TraceResult tr;
	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, m_pPlayer->edict(), &tr);

	// Retail FUN_1007d470 (frisch dekompiliert 2026-12-15) erzeugt den
	// Strahl mit sprite "sprites/xbeam1.spr" und setzt:
	//   width (pev->scale +0x144) = 45 - (int)(POWER * -6.0) [RANGE < 3: -20]
	//   noise (pev->body  +0x114) = max(0, (int)((POWER - (+0xac)) * 1.3)
	//                               + 2*(RANGE - (+0xac))) [+50 bei RANGE < 3]
	// (+0xa4 = RANGE, +0xa8 = POWER, +0xac = LIGHTNING-Rohwert = m_iVoltage+1;
	// Konstanten 0x100f2974 = -6.0, 0x100fa4e8 = 1.3 aus der DLL).
	// Frueher standen hier pauschal Breite 40 und Noise 20 ohne Beleg.
	const int iVoltageRaw = m_iVoltage + 1;
	int iBeamWidth = 45 + (int)(m_iPower * 6.0f);
	if (m_iRange < 3)
		iBeamWidth -= 20;
	int iBeamNoise = (int)((float)(m_iPower - iVoltageRaw) * 1.3f)
		+ 2 * (m_iRange - iVoltageRaw);
	if (iBeamNoise < 0)
		iBeamNoise = 0;
	if (m_iRange < 3)
		iBeamNoise += 50;
	// Retail FUN_1007e4d0 (Anfang) berechnet die Strahlfarbe:
	//   R = (int)((+0xac)*120.0 - POWER*5.0)
	//   G = (int)(POWER*114.0 - (+0xac)*13.0 - RANGE)
	//   B = (int)(RANGE*100.0 - POWER*10.0)
	// jeweils auf 0..255 geklemmt; FUN_1007d110 setzt brightness 230
	// (+0x14c, 0x43660000) und FUN_1007d470 Scrollrate 10 (+0x134).
	int iBeamR = (int)((float)iVoltageRaw * 120.0f - (float)m_iPower * 5.0f);
	int iBeamG = (int)((float)m_iPower * 114.0f - (float)iVoltageRaw * 13.0f - (float)m_iRange);
	int iBeamB = (int)((float)m_iRange * 100.0f - (float)m_iPower * 10.0f);
	if (iBeamR < 0) iBeamR = 0; else if (iBeamR > 255) iBeamR = 255;
	if (iBeamG < 0) iBeamG = 0; else if (iBeamG > 255) iBeamG = 255;
	if (iBeamB < 0) iBeamB = 0; else if (iBeamB > 255) iBeamB = 255;

	if (!m_pBeam)
	{
		m_pBeam = CBeam::BeamCreate(BEAMGUN_BEAM_SPRITE, iBeamWidth);
		// Retail FUN_1007d470 + FUN_1007d110: Strahl ist BEAM_ENTPOINT mit
		// Start am Einschlagpunkt und Ende am Spieler-Entity,
		// SetEndAttachment(1) (= Attachment 0 in v_beam.mdl) und FL_FLOAT
		// (pev->flags |= 0x8000). Xash setzt die Attachments der lokalen
		// Spieler-Entity in CL_LinkPlayers auf origin; der Client-Bridge in
		// cl_dll/view.cpp (V_SyncViewModelAttachment) kopiert deshalb vor
		// dem Rendern das Viewmodel-Attachment 0 auf den lokalen Spieler.
		m_pBeam->PointEntInit(tr.vecEndPos, m_pPlayer->entindex());
		m_pBeam->SetEndAttachment(1);
		m_pBeam->pev->flags |= FL_FLOAT;
		m_pBeam->SetColor(iBeamR, iBeamG, iBeamB);
		m_pBeam->SetBrightness(230);
		m_pBeam->SetScrollRate(10);
		m_pBeam->SetNoise(iBeamNoise);
		// Beleg fuer die A/B-Messung der Streuung: seitlicher Abstand des
		// unregelmaessigen Endpunkts von der ungestreuten Blickachse.
		const float flLateral = (vecEnd - (vecSrc + vecAiming * (float)BeamReach())).Length();
		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
			ALERT(at_console, UTIL_VarArgs("[beam] strahl: reichweite=%d schaden=%.1f range=%d power=%d voltage=%d breite=%d noise=%d farbe=%d,%d,%d helligkeit=%d scroll=10 ende=%.0f treffer=%d ziel=%s src=%.0f,%.0f,%.0f streu=%.2f\n",
				BeamReach(), BeamDamage(), m_iRange, m_iPower, m_iVoltage,
				iBeamWidth, iBeamNoise, iBeamR, iBeamG, iBeamB, 230,
				(tr.vecEndPos - vecSrc).Length(), tr.flFraction < 1.0f ? 1 : 0,
				tr.pHit ? STRING(tr.pHit->v.classname) : "-",
				vecSrc.x, vecSrc.y, vecSrc.z, flLateral));
		if (tr.pHit && CVAR_GET_FLOAT("gm_info") > 1.0f)
			ALERT(at_console, UTIL_VarArgs("[beam] zielinfo: hp=%.0f takedamage=%d idx=%d\n",
				tr.pHit->v.health, tr.pHit->v.takedamage, ENTINDEX(tr.pHit)));

		// Retail: Schuss-Sequenz "fire" (Index 4, v_beam.mdl) beim Start des Strahls (findings/weapons/anim_index_abgleich_2026-11-01.md).
		SendWeaponAnim(4);
		EMIT_SOUND_DYN(m_pPlayer->edict(), CHAN_WEAPON, "weapons/egon_windup2.wav", 1.0, ATTN_NORM, 0, 100);
		EMIT_SOUND_DYN(m_pPlayer->edict(), CHAN_STATIC, "weapons/egon_run3.wav", 1.0, ATTN_NORM, SND_CHANGE_VOL, 100);
	}
	else
	{
		// Retail FUN_1007d110: BEAM_ENTPOINT-Start (pev->origin) jeden Tick
		// auf den Trace-Endpunkt setzen; Ende bleibt am Spieler-Attachment.
		// RelinkBeam haelt die Bounding-Box/PVS fuer das Custom-Entity aktuell.
		m_pBeam->SetStartPos(tr.vecEndPos);
		m_pBeam->RelinkBeam();
		m_pBeam->SetColor(iBeamR, iBeamG, iBeamB);
		m_pBeam->SetBrightness(230);
		if (CVAR_GET_FLOAT("gm_info") > 0.0f)
		{
			const float flLateral = (vecEnd - (vecSrc + vecAiming * (float)BeamReach())).Length();
			ALERT(at_console, UTIL_VarArgs("[beam] strahl: reichweite=%d schaden=%.1f range=%d power=%d voltage=%d breite=%d noise=%d farbe=%d,%d,%d helligkeit=%d scroll=10 ende=%.0f treffer=%d ziel=%s src=%.0f,%.0f,%.0f streu=%.2f\n",
				BeamReach(), BeamDamage(), m_iRange, m_iPower, m_iVoltage,
				iBeamWidth, iBeamNoise, iBeamR, iBeamG, iBeamB, 230,
				(tr.vecEndPos - vecSrc).Length(), tr.flFraction < 1.0f ? 1 : 0,
				tr.pHit ? STRING(tr.pHit->v.classname) : "-",
				vecSrc.x, vecSrc.y, vecSrc.z, flLateral));
		}
	}

	if (gpGlobals->time >= m_flAmmoUseTime)
	{
		// Retail checks the player's ammo pool and debits one battery from it
		// on the discharge timer; the beamgun has no local clip (iMaxClip=-1).
		if (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] > 0)
			m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType]--;
		// Retail Spawn defaults (+0xa4=3, +0xa8=2), selecting 0.12 s.
		m_flAmmoUseTime = gpGlobals->time + 0.12f;
	}

	if (tr.flFraction < 1.0)
	{
		CBaseEntity* pEntity = CBaseEntity::Instance(tr.pHit);
		if (pEntity && 0 != pEntity->pev->takedamage)
		{
			// Retail FUN_1007c7c0, Verzweigung auf takedamage (+0x16c),
			// RANGE-Kennung +0x140 (RANGE 1/2 = 1) und Timer +0x13c:
			//   RANGE 1/2 + treffer + Timer == 0 -> EIN TraceAttack mit +0xc8
			//     (volle Spannung), Sound weapons/overheat.wav, Timer = time+0.8.
			//   RANGE 1/2 + treffer + Timer != 0 -> kein Schaden (Fenster laeuft).
			//   RANGE 3/4 -> Normalpfad (zwei TraceAttacks, s. u.).
			const bool bShortRange = (m_iRange == 1 || m_iRange == 2);
			const bool bTaserShot = (bShortRange && m_flTaserUntil == 0.0f);
			const bool bNormalDamage = (!bShortRange) || false;

			if (bTaserShot)
			{
				const float flHealthBefore = pEntity->pev->health;
				ClearMultiDamage();
				// 0x1007cd2a..0x1007cd58: push 0x400, push [esi+0xc8].
				pEntity->TraceAttack(m_pPlayer->pev, BeamOverheat(), vecAiming, &tr, DMG_ENERGYBEAM);
				ApplyMultiDamage(m_pPlayer->pev, m_pPlayer->pev);

				// 0x1007cd5b..0x1007cd7d: EmitSound(weapons/overheat.wav,
				// vol 0.98, attn 0.8, flags 0, pitch 100).
				EMIT_SOUND_DYN(m_pPlayer->edict(), CHAN_WEAPON, "weapons/overheat.wav", 0.98, 0.8, 0, 100);
				m_flTaserUntil = gpGlobals->time + 0.8f;

				if (CVAR_GET_FLOAT("gm_info") > 0.0f)
					ALERT(at_console, UTIL_VarArgs("[beam] tazer: ziel=%s schaden=%.1f lp_vor=%.1f lp_nach=%.1f timer=%.2f\n",
						STRING(pEntity->pev->classname), BeamOverheat(), flHealthBefore,
						pEntity->pev->health, m_flTaserUntil));
			}
			else if (bNormalDamage)
			{
				const float flHealthBefore = pEntity->pev->health;
				ClearMultiDamage();
				// Retail FUN_1007c7c0 ruft TraceAttack zweimal: erst +0xc4 mit
				// DMG_ENERGYBEAM (0x400, 0x1007cdea), dann +0xc8*0.5 mit
				// DMG_SHOCK (0x100, 0x1007ce2c; Faktor 0.5 = 0x100e9388).
				pEntity->TraceAttack(m_pPlayer->pev, BeamDamage(), vecAiming, &tr, DMG_ENERGYBEAM);
				pEntity->TraceAttack(m_pPlayer->pev, BeamOverheat() * 0.5f, vecAiming, &tr, DMG_SHOCK);
				ApplyMultiDamage(m_pPlayer->pev, m_pPlayer->pev);

				// Messzeile fuer den Treffernachweis: der Wert kommt aus
				// BeamDamage() (Retail +0xc4), die Lebenspunkte zeigen, was
				// tatsaechlich ankam (inkl. Ruestung/Skalierung des Ziels).
				if (CVAR_GET_FLOAT("gm_info") > 0.0f)
					ALERT(at_console, UTIL_VarArgs("[beam] treffer: ziel=%s lp_vor=%.1f lp_nach=%.1f schaden=%.1f\n",
						STRING(pEntity->pev->classname), flHealthBefore, pEntity->pev->health,
						flHealthBefore - pEntity->pev->health));
			}
		}
	}

	// 0x1007cfb2: waehrend des RANGE-1/2-Fensters (time < +0x13c) ruft jeder
	// Tick FUN_1007d5c0 (7 Lightning-Strahlen); danach uebernimmt der Prolog.
	if ((m_iRange == 1 || m_iRange == 2) && m_flTaserUntil != 0.0f
		&& gpGlobals->time < m_flTaserUntil)
	{
		TaserVolley(vecSrc, vecAiming);
	}

	// Retail +0xa8 defaults to 2: two heat points per due tick. Retail
	// schedules ticks at 0.1 s (single-player) or 0.16 s (multiplayer).
	if (gpGlobals->time > m_flNextHeatTick)
	{
		// Retail 0x1007e920..0x1007ea9c: bei LIGHTNING-Option BALL/NONE
		// (+0xac > 3, also Optionsindex 3/4) wuerfelt der Tick mit 10 %
		// (`+0xd0 = 0.1`, `fcomp [esi+0xd0]`). Bei Treffer: Munitionspool
		// -20 (unter 10 kein Ausloesen, unter 20 auf 0), Hitze 90 bzw. 100
		// (`setg` auf >0x4b = 75), danach wird `FUN_1007fc40` gerufen - das
		// ist der `ball_lightning`-Erzeuger (Vtable 0x100fa274, Funktion
		// 0x1007bfaf traegt den Namen `ball_lightning`).
		if (m_iVoltage > 3 && RANDOM_FLOAT(0.0f, 1.0f) < 0.1f)
		{
			int* piAmmo = &m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType];

			if (*piAmmo >= 10)
			{
				*piAmmo = (*piAmmo < 20) ? 0 : *piAmmo - 20;
				m_flHeat = (m_flHeat > 75.0f) ? 100.0f : 90.0f;

				// Retail FUN_1007e4d0 (Ball-Zweig): Ursprung ist param_1 =
				// EyePosition (Vtable +0x1f8), Winkel = pev->v_angle,
				// Geschwindigkeit 400*v_forward. Kein +forward*32!
				UTIL_MakeVectors(m_pPlayer->pev->v_angle);
				const Vector vecSpawn = m_pPlayer->EyePosition();
				CBaseEntity* pBall = CBaseEntity::Create("ball_lightning", vecSpawn, m_pPlayer->pev->v_angle, m_pPlayer->edict());

				// Retail FUN_1007fc40 (frisch dekompiliert 2026-12-15):
				// SetOrigin(origin), pev+0x50..0x58 = uebergebene Winkel,
				// AngleVectors(angles), velocity = 400 * v_forward
				// (Aufrufer 0x1007e4d0 uebergibt player->pev->v_angle,
				// Offset 0x74). Der Ball fliegt also mit 400 Units/s in
				// Blickrichtung; ohne Geschwindigkeit blieb er im Port stehen.
				if (pBall)
					pBall->pev->velocity = gpGlobals->v_forward * 400.0f;

				if (CVAR_GET_FLOAT("gm_info") > 0.0f)
					ALERT(at_console, UTIL_VarArgs("[beam] ueberlast: munition=%d hitze=%.0f voltage=%d ball=%d v=%.0f origin=%.0f,%.0f,%.0f\n",
						*piAmmo, m_flHeat, m_iVoltage, pBall ? 1 : 0,
						pBall ? pBall->pev->velocity.Length() : 0.0f,
						vecSpawn.x, vecSpawn.y, vecSpawn.z));
			}
		}

		// Retail 0x1007eb0e: `fld [esi+0xa8]` + `__ftol`, danach 1..4 x
		// `inc [esi+0xe8]` plus ein weiteres `inc` - der Hitzuzuwachs pro Tick
		// ist also die POWER-Option (Default 2 -> +2, wie bisher).
		m_flHeat = V_min(m_flHeat + (float)m_iPower, 100.0f);
		m_flNextHeatTick = gpGlobals->time + (g_pGameRules->IsMultiplayer() ? 0.16f : 0.1f);
		if (CVAR_GET_FLOAT("gm_info") > 1.0f)
			ALERT(at_console, UTIL_VarArgs("[beam] hitzetick: t=%.2f hitze=%.0f power=%d naechster=%.2f\n",
				gpGlobals->time, m_flHeat, m_iPower, m_flNextHeatTick));
		SendHeatHud(m_pPlayer);

		// Retail 0x1007ea9c: `cmpl $0x50,0xe8(%esi)` — ab Hitze 80 Glow an
		// (PlaybackEvent mit bparam1 = 1, bparam2 = 1). Der Uebergang wird nur
		// einmal ausgeloest, nicht pro Tick.
		if (!m_bHeatGlow && m_flHeat >= 80.0f)
		{
			float flZero[3] = {0.0f, 0.0f, 0.0f};
			PLAYBACK_EVENT_FULL(0, m_pPlayer->edict(), m_usHeat, 0.0,
				flZero, flZero, 0.0f, 0.0f, 0, 0, 1, 1);
			m_bHeatGlow = true;
		}

		if (m_flHeat >= 100.0f && !m_bOverheated)
		{
			if (CVAR_GET_FLOAT("gm_info") > 1.0f)
				ALERT(at_console, UTIL_VarArgs("[beam] ueberhitzt: t=%.2f hitze=%.0f power=%d\n",
					gpGlobals->time, m_flHeat, m_iPower));
			m_bOverheated = true;
			m_flOverheatStart = gpGlobals->time;
			m_pPlayer->m_flNextAttack = gpGlobals->time + 5.0f;
			m_flTimeWeaponIdle = gpGlobals->time + 0.2f;
			EMIT_SOUND_DYN(m_pPlayer->edict(), CHAN_WEAPON, "weapons/electro4.wav", 1.0, ATTN_NORM, 0, 100);
		}
	}

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 0.1;
	m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.1;

	if (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		EndAttack();
}

void CBeamGun::SecondaryAttack()
{
	SparkDischarge();

	// CORRECTION (2026-09-05): SecondaryAttack also fires a 3-tracer
	// volley toward a nearby living enemy when one exists (see file
	// header) - the original's exact lock-on condition/cooldown was
	// not cleanly resolved, approximated here as "has a nearby target"
	// gated on this weapon's own cooldown timer.
	if (gpGlobals->time >= m_flNextTracerVolley)
	{
		UTIL_MakeVectors(m_pPlayer->pev->v_angle);
		Vector vecSrc = m_pPlayer->GetGunPosition();
		CBaseEntity* pTarget = FindLightningBugTarget(m_pPlayer, vecSrc);
		if (pTarget)
		{
			for (int i = 0; i < 3; i++)
			{
				CBaseEntity* pTracer = CBaseEntity::Create("tracer", vecSrc, m_pPlayer->pev->v_angle, m_pPlayer->edict());
				if (pTracer)
				{
					pTracer->pev->velocity = gpGlobals->v_forward * 500 + Vector(RANDOM_FLOAT(-40, 40), RANDOM_FLOAT(-40, 40), RANDOM_FLOAT(-40, 40));
					static_cast<CGrenade*>(pTracer)->m_hEnemy = pTarget;
				}
			}
			m_flNextTracerVolley = gpGlobals->time + 1.0;
		}
	}

	m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 0.5;
}

void CBeamGun::SparkDischarge()
{
	// Confirmed (0x1007dc60): a purely cosmetic 7-way random spark
	// temp-entity burst around the muzzle, NOT a ball_lightning spawn
	// - see file header correction.
	UTIL_MakeVectors(m_pPlayer->pev->v_angle);
	Vector vecSrc = m_pPlayer->GetGunPosition();

	for (int i = 0; i < 7; i++)
	{
		Vector vecSpark = vecSrc + gpGlobals->v_forward * RANDOM_FLOAT(8, 32) + Vector(RANDOM_FLOAT(-16, 16), RANDOM_FLOAT(-16, 16), RANDOM_FLOAT(-16, 16));

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, vecSpark);
		WRITE_BYTE(TE_SPARKS);
		WRITE_COORD(vecSpark.x);
		WRITE_COORD(vecSpark.y);
		WRITE_COORD(vecSpark.z);
		MESSAGE_END();
	}

	EMIT_SOUND_DYN(m_pPlayer->edict(), CHAN_WEAPON, "weapons/electro4.wav", 1.0, ATTN_NORM, 0, 100);
}

void CBeamGun::WeaponIdle()
{
	// Retail 0x1007dc60 (WeaponIdle): behandelt zuerst das Taser-Fenster
	// (+0x13c). Es laeuft auch nach dem Loslassen der Feuertaste weiter
	// (FUN_1007d5c0 wird im 10-Hz-Takt erneut gerufen) und räumt bei Ablauf
	// auf: Timer 0, Spieler 1.0 s gesperrt.
	if (m_flTaserUntil != 0.0f)
	{
		if (gpGlobals->time > m_flTaserUntil)
		{
			if (CVAR_GET_FLOAT("gm_info") > 0.0f)
				ALERT(at_console, UTIL_VarArgs("[beam] tazer_ende: t=%.2f (idle)\n", gpGlobals->time));
			m_flTaserUntil = 0.0f;
			m_pPlayer->m_flNextAttack = gpGlobals->time + 1.0f;
			return;
		}

		if (m_flTimeWeaponIdle <= UTIL_WeaponTimeBase())
		{
			UTIL_MakeVectors(m_pPlayer->pev->v_angle);
			const Vector vecSrc = m_pPlayer->GetGunPosition();
			const Vector vecAiming = gpGlobals->v_forward;
			TaserVolley(vecSrc, vecAiming);
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 0.1f;
			if (m_flNextPrimaryAttack <= UTIL_WeaponTimeBase())
				m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.1f;
		}
		return;
	}

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	if (m_pBeam)
		EndAttack();

	SendWeaponAnim(0);
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + RANDOM_FLOAT(10, 15);
}

// Retail: beim Aufnehmen die Anpassungs-Items verteilen (customize_items.cpp)
void CBeamGun::AddToPlayer(CBasePlayer* pPlayer)
{
	CBasePlayerWeapon::AddToPlayer(pPlayer);
	pPlayer->GiveNamedItem("cust_1BeamFrequency");
	pPlayer->GiveNamedItem("cust_2BeamCurrent");
	pPlayer->GiveNamedItem("cust_3BeamVoltage");
}
