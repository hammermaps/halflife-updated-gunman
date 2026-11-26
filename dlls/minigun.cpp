//=========================================================
// weapon_minigun (Alias: weapon_mechagun) - CMinigun. Third of the
// six points deferred during the map-driven pass (see
// findings/weapons/weapon_minigun.md and
// [[project-weapon-minigun-deferred]] memory) to be picked up.
//
// Decompiled fresh from gunman.dll this session: LINK-equivalent
// constructor sets classname "weapon_minigun" always (even spawned as
// "weapon_mechagun"), vtable @0x100fd30c, Spawn @0x10094c70, Precache
// @0x10094d30. Confirms findings/weapons/weapon_minigun.md exactly:
// weapon ID 0x1c(28), world model "models/w_mechagun.mdl", ammo type
// "9mm" (generic, shared with weapon_mp5/weapon_glock - confirmed via
// the Session-72 GetItemInfo decompile), iMaxClip=200, iWeight=-10.
// Precache confirms model "models/p_9mmAR.mdl" (stock Half-Life's MP5
// playermodel, reused unchanged - dlls/mp5.cpp is left completely
// untouched, only used here as a reference for standard hitscan
// weapon structure), muzzle-flash sprite "sprites/muzlblue.spr", shell
// casing model "models/shell.mdl", three machine-gun fire sounds
// (hks1/2/3.wav, the same "hks" sounds already reused for several
// monster_human_*/CChopper attacks elsewhere in this project), and
// the two confirmed spin sounds "weapons/MechaSpinUp.wav"/
// "weapons/MechaSpinDown.wav". Two network events registered:
// "events/gw_minigun.sc" and "events/gw_minigunHeat.sc" (the latter
// shared with weapon_beamgun, per the findings doc - not literally
// shared code between the two weapons here, just the same event
// name/heat-bar HUD convention).
//
// Spawn's `DAT_101322d8` check is CGameRules::IsMultiplayer(): in the
// Retail multiplayer path it sets a pev flag and an internal byte. The
// exact downstream use of those two writes remains unresolved, so they
// are not reproduced speculatively.
//
// CORRECTION (2026-09-05, later same-day pass): the initial version of
// this file guessed a 1-second "spin-up before firing" gate. Fresh
// decompile of the real PrimaryAttack (0x10094f80, address was known
// but unread at the time - findings/weapons/primaryattack_
// breakthrough.md flagged it as "not yet decompiled") shows there is
// NO windup delay - every call fires immediately. Confirmed instead:
//   - Normal mode fires 1 pellet per call at a confirmed 0.02618 rad
//     spread (matches this project's VECTOR_CONE_3DEGREES exactly),
//     0.2s between shots, heat +1 per shot.
//   - Retail has a runtime customization toggle in vtable slot 68
//     (ApplyCustomSetting), separate from SecondaryAttack. Its transition
//     state machine is documented in findings/weapons/weapon_minigun.md;
//     it is not implemented here yet. The resulting Barrel Spin mode fires
//     2 pellets per call at 0.08716 rad spread
//     (0.05234 in multiplayer), 0.1s between shots, same 1-ammo cost
//     per call despite the double pellet count. The `cust_1MinigunSpin`
//     inventory item enables the customization UI; its exact client-side
//     selection command and the server transition path are still open.
//   - Heat counter caps at 100 and forces an overheat lockout. Retail's
//     default holster cooling is implemented in UpdateClientData below;
//     the custom cooling gates/mode are still unresolved.
// The precached MechaSpinUp.wav/MechaSpinDown.wav sounds are real but
// their exact trigger site was not conclusively located in
// PrimaryAttack itself - kept here as cosmetic transition sounds
// (played once when firing resumes after an idle period / once when
// forced into overheat lockout) rather than a per-shot windup gate.
//=========================================================

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "monsters.h"
#include "weapons.h"
#include "saverestore.h"
#include "effects.h"
#include "gamerules.h"
#include "UserMessages.h"
#include "dbg_log.h"

#define MINIGUN_HEAT_PER_SHOT 1 // Retail m_iTemp is an integer; spin mode's +2 remains unported
#define MINIGUN_HEAT_MAX 100	  // confirmed
#define MINIGUN_FIRE_DELAY 0.2	  // confirmed

class CMinigun : public CBasePlayerWeapon
{
public:
	void Spawn() override;
	void Precache() override;
	bool GetItemInfo(ItemInfo* p) override;
	bool Deploy() override;
	void AddToPlayer(CBasePlayer* pPlayer) override;
	void Holster() override;

	void PrimaryAttack() override;
	void WeaponIdle() override;
	bool UpdateClientData(CBasePlayer* pPlayer) override;
	bool Save(CSave& save) override;
	bool Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];
	bool ShouldWeaponIdle() override { return true; }

private:
	void SpinDown();
	void SpinUp();
	void SecondaryAttack() override;
	void AmmoHudUpdate();

	bool m_bSpinning = false;
	int m_iSpinState = 0;
	int m_iOverheating = 0;
	int m_iTemp = 0;
	float m_flTimeStartOverheating = 0;
	float m_flNextTempChangeTime = 0;
	float m_flNextTempDrop = 0;
	float m_flSpinKeepUntil = 0; // Lauf bleibt bis dahin in Rotation
	bool m_bWaterCooled = false;
	int m_iLastHudHeat = -1;

	// Retail: +0xe4 = gw_minigun.sc, +0xe6 = gw_minigunHeat.sc (16-Bit-Indizes).
	unsigned short m_usFire = 0;
	unsigned short m_usFireHeat = 0;
};
LINK_ENTITY_TO_CLASS(weapon_minigun, CMinigun);
LINK_ENTITY_TO_CLASS(weapon_mechagun, CMinigun);

TYPEDESCRIPTION CMinigun::m_SaveData[] =
{
	DEFINE_FIELD(CMinigun, m_bSpinning, FIELD_BOOLEAN),
	DEFINE_FIELD(CMinigun, m_iSpinState, FIELD_INTEGER),
	DEFINE_FIELD(CMinigun, m_iOverheating, FIELD_INTEGER),
	DEFINE_FIELD(CMinigun, m_iTemp, FIELD_INTEGER),
	DEFINE_FIELD(CMinigun, m_flTimeStartOverheating, FIELD_TIME),
	DEFINE_FIELD(CMinigun, m_flNextTempChangeTime, FIELD_TIME),
	DEFINE_FIELD(CMinigun, m_flNextTempDrop, FIELD_TIME),
	DEFINE_FIELD(CMinigun, m_bWaterCooled, FIELD_BOOLEAN),
};

IMPLEMENT_SAVERESTORE(CMinigun, CBasePlayerWeapon);

void CMinigun::Spawn()
{
	pev->classname = MAKE_STRING("weapon_minigun");
	Precache();
	m_iId = WEAPON_MINIGUN;
	SET_MODEL(ENT(pev), "models/w_mechagun.mdl");

	FallInit();
}

void CMinigun::Precache()
{
	PrecacheModel("models/v_mechagun.mdl");
	PrecacheModel("models/w_mechagun.mdl");
	PrecacheModel("models/p_9mmAR.mdl");
	PrecacheModel("models/shell.mdl");
	PrecacheModel("sprites/muzlblue.spr");
	PrecacheSound("items/9mmclip1.wav");
	PrecacheSound("weapons/electro4.wav");
	PrecacheSound("weapons/hks1.wav");
	PrecacheSound("weapons/hks2.wav");
	PrecacheSound("weapons/hks3.wav");
	PrecacheSound("weapons/MechaSpinUp.wav");
	PrecacheSound("weapons/MechaSpinDown.wav");
	m_usFire = PrecacheEvent(1, "events/gw_minigun.sc");
	m_usFireHeat = PrecacheEvent(1, "events/gw_minigunHeat.sc");
}

bool CMinigun::GetItemInfo(ItemInfo* p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "9mm";
	p->iMaxAmmo1 = 200; // Retail GetItemInfo schreibt hier die Konstante 0xc8 = 200.
	p->pszAmmo2 = nullptr;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP; // Retail: ItemInfo +0x1c = -1.
	p->iSlot = 3;      // Retail: ItemInfo +0x00 = 3.
	p->iPosition = 0;  // Retail: ItemInfo +0x04 = 0.
	p->iId = m_iId = WEAPON_MINIGUN;
	p->iFlags = 0;
	p->iWeight = -10;

	return true;
}

bool CMinigun::Deploy()
{
	m_bSpinning = false;
	m_iClip = m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType]; // Anzeige: Pool als Magazinwert
	return DefaultDeploy("models/v_mechagun.mdl", "models/p_9mmAR.mdl", 0, "mp5");
}

void CMinigun::Holster()
{
	m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.5;
	SpinDown();
}

void CMinigun::SpinDown()
{
	if (m_bSpinning)
	{
		EMIT_SOUND_DYN(m_pPlayer->edict(), CHAN_WEAPON, "weapons/MechaSpinDown.wav", 1.0, ATTN_NORM, 0, 100);
		// Retail: Ausklang-Sequenz "spindown" (Index 5, v_mechagun.mdl; Sendung im Original belegt).
		SendWeaponAnim(5);
		m_bSpinning = false;
	}
	m_iSpinState = 0;
}

void CMinigun::AmmoHudUpdate()
{
	// TempX überträgt Waffen-ID und Hitze. Nur geänderte ganzzahlige Werte
	// senden; Retail aktualisiert den Wert ebenfalls nur bei Änderungen.
	const int iHeat = m_iTemp;
	if (iHeat == m_iLastHudHeat)
		return;
	m_iLastHudHeat = iHeat;

	MESSAGE_BEGIN(MSG_ONE, gmsgTempX, nullptr, m_pPlayer->pev);
	WRITE_BYTE(m_iId);
	WRITE_BYTE(iHeat);
	MESSAGE_END();
}

void CMinigun::PrimaryAttack()
{
	// Retail (Befund 2026-11-01, weapon_minigun.md Nachtrag 2/5): Munition kommt aus dem Spielerpool, nicht aus einem Magazin.
	if (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
	{
		PlayEmptySound();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.2;
		SpinDown();

		// Retail 0x1009501e..0x1009503a: im No-Ammo-Zweig
		// PlaybackEvent(0, player, m_usFireHeat(+0xe6), 0.0, g_vecZero,
		//   g_vecZero, 0,0,0,0, bparam1 = 1, 0) — Heat-Anzeige aus.
		{
			float flZero[3] = {0.0f, 0.0f, 0.0f};
			PLAYBACK_EVENT_FULL(0, m_pPlayer->edict(), m_usFireHeat, 0.0,
				flZero, flZero, 0.0f, 0.0f, 0, 0, 1, 0);
		}
		return;
	}

	if (!m_bSpinning)
	{
		m_bSpinning = true;
		EMIT_SOUND_DYN(m_pPlayer->edict(), CHAN_WEAPON, "weapons/MechaSpinUp.wav", 1.0, ATTN_NORM, 0, 100);
	}

	m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType]--;
	m_iClip = m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType]; // Entscheidung 2026-11-01: Magazinanzeige zeigt den Pool (HUD liest m_iClip, siehe weapon_minigun.md Nachtrag 7)
	const float flNow = UTIL_WeaponTimeBase();
	if (m_iOverheating == 0 && m_flNextTempChangeTime < flNow)
	{
		m_iTemp += m_iSpinState == 1 ? 2 : MINIGUN_HEAT_PER_SHOT;
		const float flHeatStep = m_iSpinState == 1 ? 0.1f : MINIGUN_FIRE_DELAY;
		m_flNextTempChangeTime = flNow + (m_bWaterCooled ? flHeatStep * 2.0f : flHeatStep);

		if (m_iTemp > 99)
		{
			m_iTemp = MINIGUN_HEAT_MAX;
			m_iOverheating = 1;
			m_flTimeStartOverheating = flNow;

			// Retail (Ueberhitzungszweig, 0x100952a5-Nachbar): Heat-Event mit
			// bparam1 = 1, sonst Nullen — gleiche Form wie im No-Ammo-Zweig.
			{
				float flZero[3] = {0.0f, 0.0f, 0.0f};
				PLAYBACK_EVENT_FULL(0, m_pPlayer->edict(), m_usFireHeat, 0.0,
					flZero, flZero, 0.0f, 0.0f, 0, 0, 1, 0);
			}
		}
		AmmoHudUpdate();
	}

	// Retail spielt das Feuer-Event VOR dem Trefferpfad ab
	// (0x1009501e..0x10095055, `g_engfuncs.pfnPlaybackEvent` = 0x1013250c):
	//   PlaybackEvent(0, player, m_usFire(+0xe4), 0.0, g_vecZero, g_vecZero,
	//                 fparam1 = this+0xcc, fparam2 = gpGlobals->time,
	//                 iparam1 = Spreizfall, iparam2 = Spin-Zustand,
	//                 bparam1 = player+0x114, bparam2 = 0)
	// Belegt: Indexfeld +0xe4, g_vecZero als origin/angles (0x101322f0 ist
	// 12 Byte Null in .data), iparam1-Werte 1/2/3/4 aus der Verzweigung
	// (0.08716 / 0.02618 / 0.17365 / 0.05234), iparam2 = param_1[0x28].
	// NICHT belegt: Bedeutung von Feld +0xcc (fparam1) und von
	// player+0x114 (bparam1) — hier 0.0 bzw. 0; der Client nutzt fparam1 nur
	// fuer die Animationswahl (fparam1 < fparam2) und bparam1 als Body.
	{
		int iSpreadCase = 2; // Normalmodus
		float flZero[3] = {0.0f, 0.0f, 0.0f}; // Retail nutzt g_vecZero (0x101322f0)

		if (m_iOverheating != 0)
			iSpreadCase = 3;
		else if (m_iSpinState == 1)
			iSpreadCase = m_bWaterCooled ? 4 : 1;

		PLAYBACK_EVENT_FULL(0, m_pPlayer->edict(), m_usFire, 0.0,
			flZero, flZero, 0.0f, gpGlobals->time,
			iSpreadCase, m_iSpinState, 0, 0);
	}

	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecAiming = m_pPlayer->GetAutoaimVector(AUTOAIM_5DEGREES);

	// Abweichung (Nutzerwunsch 2026-11-08): Muendungsrauch als
	// Engine-Temp-Entity, serverseitig gedrosselt (Dauerfeuer).
	UTIL_MuzzleSmoke(vecSrc, vecAiming);

	// Retail (0x100953df-0x10095455): FireBullets bekommt Streuung 0x3db27eb6 = 0.08716
	// (+-5 Grad, VECTOR_CONE_10DEGREES) und Distanz 0x46000000 = 8192. Kugeltyp ist dort 2
	// (Enum-Wert, Zuordnung zu BULLET_PLAYER_9MM nicht belegt -> unveraendert).
	// Retail reicht als Schaden den Skill-Wert fuer Kugeltyp 2 weiter, und Typ 2 laedt im
	// Retail aus sk_9mmAR_bullet (0x10136fb4, gesetzt aus Cvar 0x1011a440 "sk_9mmAR_bullet").
	FireBullets(1, vecSrc, vecAiming, VECTOR_CONE_10DEGREES, 8192, BULLET_PLAYER_9MM, 4,
		(int)gSkillData.gunman9mmARDamage);

	// Sound und Viewmodel-Animation kommen aus dem Event-Handler
	// (EV_MinigunFire: weapons/hks1..3.wav + EV_WeaponAnimation(2/4));
	// die frueheren Server-Aufrufe hier erzeugten beides doppelt.
	pev->effects |= EF_MUZZLEFLASH;

	m_pPlayer->pev->punchangle.x -= 1;

	// Retail setzt den Angriffs-Timer direkt nach dem Event auf `time + 0.1`
	// (0x100952ec, Feld 0x80). Gegenprobe: die Gauss-Pistole prueft in ihrer
	// Angriffssperre genau dasselbe Feld 0x80 gegen gpGlobals->time (0x100918d9),
	// damit ist 0x80 der "naechster Primaerangriff"-Timer. MINIGUN_FIRE_DELAY (0.2)
	// bleibt nur fuer die Hitzeschritt-Logik erhalten.
	m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.1f;
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + MINIGUN_FIRE_DELAY;

	if (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		SpinDown();
}

void CMinigun::SpinUp()
{
	m_iSpinState = 1;
	// Latch: der Lauf bleibt mindestens 2 s in Rotation, auch wenn der
	// Client den Tastenzustand nicht durchreicht.
	m_flSpinKeepUntil = UTIL_WeaponTimeBase() + 2.0f;
	if (!m_bSpinning)
	{
		m_bSpinning = true;
		EMIT_SOUND_DYN(m_pPlayer->edict(), CHAN_WEAPON, "weapons/MechaSpinUp.wav", 1.0, ATTN_NORM, 0, 100);
	}
	// "spinup" (Index 3, 31 Frames @15 fps) dreht den Lauf hoch; danach laeuft
	// "fireloop" (Index 4, 45 fps) als Dauerrotation.
	SendWeaponAnim(3);
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 31.0f / 15.0f;
}

void CMinigun::SecondaryAttack()
{
	// Sekundaerfeuer = Lauf anwerfen (Retail: Spin-Zustandsautomat). Solange
	// die Taste haelt, bleibt der Lauf in Rotation (WeaponIdle haelt das).
	if (CVAR_GET_FLOAT("gm_info") > 0.0f)
		ALERT(at_console, "[mini] SecondaryAttack overheating=%d spin=%d\n", m_iOverheating, m_iSpinState);

	if (m_iOverheating != 0)
		return;

	if (m_iSpinState != 1)
		SpinUp();
	else
		m_flSpinKeepUntil = UTIL_WeaponTimeBase() + 2.0f;

	m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 0.3f;
}

void CMinigun::WeaponIdle()
{
	const float flNow = UTIL_WeaponTimeBase();

	if (m_iOverheating != 0)
	{
		if (m_flTimeWeaponIdle > flNow)
			return;

		if (flNow - m_flTimeStartOverheating < 5.0f)
		{
			// Retail WeaponIdle calls the PrimaryAttack vtable slot every 0.1s
			// throughout overheat; PrimaryAttack still fires but does not add heat.
			PrimaryAttack();
			m_flTimeWeaponIdle = flNow + 0.1f;
			return;
		}

		m_iOverheating = 0;
		m_iTemp = 83;
		m_flTimeWeaponIdle = flNow + 0.1f;
		AmmoHudUpdate();
		return;
	}

	// Lauf-Rotation halten, solange Sekundaerfeuer gedrueckt ist.
	if (m_iSpinState == 1)
	{
		if ((m_pPlayer->pev->button & IN_ATTACK2) != 0 || m_flSpinKeepUntil > flNow)
		{
			if (m_flTimeWeaponIdle <= flNow)
			{
				SendWeaponAnim(4); // fireloop
				m_flTimeWeaponIdle = flNow + 31.0f / 45.0f;
			}
			m_flNextTempDrop = flNow + (m_bWaterCooled ? 0.2f : 0.85f);
			return;
		}

		SpinDown();
	}

	if (m_flNextTempDrop <= flNow)
	{
		if (m_iTemp > 1)
		{
			--m_iTemp;
			AmmoHudUpdate();
		}
		const float flCoolStep = m_iSpinState == 1 ? (m_bWaterCooled ? 0.2f : 0.85f) : (m_bWaterCooled ? 0.075f : 0.2f);
		m_flNextTempDrop = flNow + flCoolStep;
	}

	if (m_flTimeWeaponIdle > flNow)
		return;

	SpinDown();
	SendWeaponAnim(0);
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + RANDOM_FLOAT(10, 15);
}

bool CMinigun::UpdateClientData(CBasePlayer* pPlayer)
{
	// Retail invokes vtable slot 67 for every item in all 11 inventory
	// categories. Its Minigun callback cools only while holstered, one
	// heat point per 0.2 s in the default (non-cooled) mode, down to 1.
	if (pPlayer && pPlayer->m_pActiveItem != this && m_iOverheating == 0 && m_flNextTempDrop < gpGlobals->time)
	{
		if (m_iTemp > 1)
		{
			--m_iTemp;
			AmmoHudUpdate();
		}
		m_flNextTempDrop = gpGlobals->time + (m_bWaterCooled ? 0.075f : 0.2f);
	}

	return CBasePlayerWeapon::UpdateClientData(pPlayer);
}


//=========================================================
// ammo_mechgunClip / ammo_minigunClip - Retail teilt sich eine Klasse
// (Vtable 0x100fd788): Modell "models/mechammo.mdl", AddAmmo gibt 20 "9mm"
// (Maximum 200), Aufnahme-Sound "items/9mmclip1.wav".
// Quelle: Frischdekompilat Spawn @0x10095e90, Precache @0x10095ec0,
// AddAmmo @0x10095ee0 (2026-10-31). In Phase 1 fehlte die Klasse im SDK.
//=========================================================
class CMechgunAmmo : public CBasePlayerAmmo
{
	void Spawn() override
	{
		Precache();
		SET_MODEL(ENT(pev), "models/mechammo.mdl");
		CBasePlayerAmmo::Spawn();
	}
	void Precache() override
	{
		PrecacheModel("models/mechammo.mdl");
		PrecacheSound("items/9mmclip1.wav");
	}
	bool AddAmmo(CBaseEntity* pOther) override
	{
		if (pOther->GiveAmmo(20, "9mm", 200) != -1)
		{
			EMIT_SOUND(ENT(pev), CHAN_ITEM, "items/9mmclip1.wav", 1, ATTN_NORM);
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(ammo_mechgunClip, CMechgunAmmo);
LINK_ENTITY_TO_CLASS(ammo_minigunClip, CMechgunAmmo);

// Retail: beim Aufnehmen die Anpassungs-Items verteilen (customize_items.cpp)
void CMinigun::AddToPlayer(CBasePlayer* pPlayer)
{
	CBasePlayerWeapon::AddToPlayer(pPlayer);
	pPlayer->GiveNamedItem("cust_1MinigunSpin");
}
