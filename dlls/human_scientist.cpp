//=========================================================
// monster_human_scientist - CHumanScientist. Second gap of the
// REBAR2* block in the map-driven pass (after ammo_chemical, see
// rebar_misc.cpp). NOT the stock SDK's friendly CScientist/CTalkMonster
// - see findings/entities/scientist_family.md: this is a hostile enemy from
// the same "Human-Bandit" combat-NPC family as human_bandit.cpp's CBanditGrunt,
// reskinned as "Human Evil Scientist" (confirmed by the FGD's own literal
// display name). Its shared precache loads Gauss/shotgun assets but does not
// prove those attacks for this class; Retail Event 1 launches a chemical
// grenade, and the death path drops weapon_SPchemicalgun. It shares real
// vtable-slot code with CBanditGrunt (Classify()==5 and the same
// Spawn-tail FUN_100aa080 and Precache-tail FUN_100aa1d0 already
// reproduced in human_bandit.cpp/human_demoman.cpp).
//
// Decompiled fresh from gunman.dll: LINK @0x100b1d00, vtable
// @0x101010ac, Spawn @0x100b1e50, Classify (slot 8, @0x100b25d0,
// confirmed constant 5 = CLASS_ALIEN_MILITARY), HandleAnimEvent (slot
// 58, @0x100b2690). KeyValue (slot 2) is the generic shared stub - no
// custom FGD keyvalues beyond the engine's own generic "skin"
// mapping, matching the doc's finding that there is no weapon-choice
// keyvalue (weapon type is fixed in code, not mapper-selectable,
// unlike CBanditGrunt's MechaGunBandit).
//
// Spawn confirms: model "models/evil_scientist.mdl", bbox
// (-16,-16,0)/(16,16,72), SOLID_SLIDEBOX, health exactly double the
// sk_scientist_h-backed DAT_10136f14 global, view_ofs.z = 50
// (0x42480000), a
// fixed weapon-type bitmask field set to the constant 0x10 (one of
// the confirmed 1/2/4/0x10/0x40/0x80 values from the shared
// schedule-selection switch documented in
// findings/entities/human_bandit_base_class.md: 0x10 selects the same
// HB_SCHED_RANGE_ROCKET branch as mode 2 (CHumanBase::GetScheduleOfType),
// whose TASK_RANGE_ATTACK1 plays this class's shoot sequence/event 1).
//
// HandleAnimEvent: event 1 throws one of four chemical-grenade variants and
// resets its cooldown. Events 4/5 run CheckTraceHullAttack (64 units, 10
// damage, DMG_SLASH) with the Retail TraceBleed skill value and bustflesh
// sound; all other events delegate to the generic monster handler. No other
// concrete ranged attack is inferred from the shared Precache tail.
//=========================================================

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "soundent.h"
#include "human_base.h"
#include "chemgrenade.h"
#include "dbg_log.h"

class CHumanScientist : public CHumanBase
{
public:
	int MonsterProfile() override { return 25; } // retail slot 59
	bool GetHeadshotGibBodygroup(int& group, int& value) override { group = 1; value = 1; return true; }
	void Spawn() override;
	void Precache() override;
	int Classify() override { return CLASS_ALIEN_MILITARY; }
	bool Save(CSave& save) override;
	bool Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];
	// CORRECTION (2026-09-05): missing SetYawSpeed() override, same
	// root cause/fix as CFriendlyGunman (human_gunman.cpp) - see
	// findings/open_items_audit_2026-09-05.md.
	// Retail @0x100b25e0 (Slot 101): Sprungtabelle
	// 1 IDLE->120, 2 GUARD->180, 3 WALK->150, 4 RUN/15 TURN_LEFT/16 TURN_RIGHT->140,
	// sonst 90. (Vorher waren WALK/RUN vertauscht und GUARD fehlte.)
	void SetYawSpeed() override
	{
		switch (m_Activity)
		{
		case ACT_IDLE:
			pev->yaw_speed = 120;
			break;
		case ACT_GUARD:
			pev->yaw_speed = 180;
			break;
		case ACT_WALK:
			pev->yaw_speed = 150;
			break;
		case ACT_RUN:
		case ACT_TURN_LEFT:
		case ACT_TURN_RIGHT:
			pev->yaw_speed = 140;
			break;
		default:
			pev->yaw_speed = 90;
			break;
		}
	}
	// BUG FIX (2026-09-05, live gameplay report): this NPC is commonly
	// puppeted by scripted_sequence "waiting"/idle-pose loops across
	// this project's maps (self-retriggering scripted_sequence chains
	// playing named, non-ACT_IDLE-tagged sequences). Without this
	// override, CBaseMonster's default SetActivity(ACT_IDLE) (called by
	// the default AI schedule between scripted waypoints, even for an
	// otherwise full combat monster) stomps pev->sequence mid-animation,
	// cutting the wait pose short and restarting it from frame 0 - same
	// root cause as CFurniture/CGenericMonster/CRenesaur/CAIGirl/
	// CFriendlyGunman. Normal combat activity switching is unaffected.
	void SetActivity(Activity NewActivity) override
	{
		if ((NewActivity == ACT_IDLE || NewActivity == ACT_RESET) && m_pCine != nullptr)
		{
			m_Activity = NewActivity;
			m_IdealActivity = NewActivity;
			return;
		}
		CBaseMonster::SetActivity(NewActivity);
	}
	void HandleAnimEvent(MonsterEvent_t* pEvent) override;
	bool TakeDamage(entvars_t* pevInflictor, entvars_t* pevAttacker, float flDamage, int bitsDamageType) override;
	void Killed(entvars_t* pevAttacker, int iGib) override;
	// Retail-Slots 80/82 (@0x100b2080 / @0x100b2050), 145 (@0x100b1de0: unbegrenzte Munition).
	bool CheckRangeAttack1(float flDot, float flDist) override;
	bool CheckMeleeAttack1(float flDot, float flDist) override;
	bool InfiniteAmmo() override { return true; }
	bool CanFireRange2() override { return false; }
	// Retail slots 143/139 @0x100adca0 / @0x100adc80: xor eax,eax;ret and empty
	// ret. The Scientist cannot crouch and never enters the shared Crouch path.
	bool CanCrouch() override { return false; }
	void Crouch() override {}
	// Retail virtual slot 126 returns attachment 0 as the scientist's gun
	// origin; the generic CBaseMonster fallback (origin + view_ofs) differs.
	Vector GetGunPosition() override;

private:
	void ThrowChemGrenade();
	void PainSound();
	// Field names follow the six-entry Retail save descriptor at 0x1012b720.
	bool m_bHasAmmo = true;		// Retail +0x2f4: Chemgun noch am Koerper (wird beim Tod abgeworfen)
	float m_painTime = 0;		// Retail +0x2f8
	float m_fearTime = 0;		// Retail +0x2fc: im Scientist-Codepfad nur Beschreibung, kein belegter Leser
	int m_iThrowType = 0;		// Retail +0x314 (Wurfart 0..3 der Chemie-Granate)
};
LINK_ENTITY_TO_CLASS(monster_human_scientist, CHumanScientist);

// Retail @0x100b2390 (vtable slot 126): GET_ATTACHMENT(edict, 0), returning
// the attachment origin. The attachment angle output is intentionally unused.
Vector CHumanScientist::GetGunPosition()
{
	Vector vecOrigin, vecAngles;
	GetAttachment(0, vecOrigin, vecAngles);
	return vecOrigin;
}

// Retail CHostileScientist saves the gun state, pain timer, toss cooldown,
// toss-ready state and toss vector. m_iThrowType is deliberately not saved:
// the six retail descriptors contain no corresponding throw-variant field.
TYPEDESCRIPTION CHumanScientist::m_SaveData[] =
{
	DEFINE_FIELD(CHumanScientist, m_bHasAmmo, FIELD_BOOLEAN),
	DEFINE_FIELD(CHumanScientist, m_painTime, FIELD_TIME),
	DEFINE_FIELD(CHumanScientist, m_fearTime, FIELD_TIME),
};
IMPLEMENT_SAVERESTORE(CHumanScientist, CHumanBase);

void CHumanScientist::Spawn()
{
	Precache();

	SET_MODEL(ENT(pev), "models/evil_scientist.mdl");
	// Retail @0x100b1e50 setzt vor MonsterInit Solid und Box; danach folgen
	// Health-Vorbelegung, Verdopplung vor MonsterInit (max_health = 2*Skillwert)
	// und erst dann HumanInit.
	pev->solid = SOLID_SLIDEBOX;
	pev->health = gSkillData.scientistHealth;
	UTIL_SetSize(pev, Vector(-16, -16, 0), Vector(16, 16, 72));
	pev->weapons = 0x10;
	m_flNextGrenadeCheck = gpGlobals->time;
	m_fThrowGrenade = false;
	m_iThrowType = RANDOM_LONG(0, 3);
	m_bHasAmmo = true;
	m_painTime = gpGlobals->time;
	// Retail verdoppelt health vor MonsterInit; MonsterInit kopiert den
	// verdoppelten Wert nach max_health.
	pev->health = gSkillData.scientistHealth * 2.0f;

	MonsterInit();
	HumanInit();
	// HumanInit setzt den (in Retail separaten) CHumanBase-Cooldown auf
	// time+1; der Scientist-eigene +0x300 bleibt in Retail auf Spawn-time.
	m_flNextGrenadeCheck = gpGlobals->time;
	pev->view_ofs = Vector(0, 0, 50); // Retail Spawn @0x100b1e50: 0x42480000
}

// Retail @0x100b2080 (Slot 80): Wurfpruefung der Chemie-Granate. Bei nicht erledigter Wartezeit gilt das alte
// Ergebnis. Das Ziel muss am Boden oder im Wasser sein; Zielpunkt = Koerperziel des Feindes relativ zu seiner
// letzten bekannten Position; Wurfbahn per Retail-VecCheckThrow (Speed 600, Gravity 1,5); Wiederholung nach 0,3 s (Erfolg) bzw. 0,2 s (Fehlschlag).
// Das Retail-Statusbit this+0xbc & 0x10 entspricht bits_COND_SEE_ENEMY;
// in diesem Zustand korrigiert Retail den Granatenwurf um den Gegner-Vorhalt.
bool CHumanScientist::CheckRangeAttack1(float flDot, float flDist)
{
	if (m_flNextGrenadeCheck > gpGlobals->time)
		return m_fThrowGrenade;

	if (m_hEnemy == nullptr)
		return false;

	if ((m_hEnemy->pev->flags & FL_ONGROUND) == 0 && m_hEnemy->pev->waterlevel == 0)
	{
		m_fThrowGrenade = false;
		return false;
	}

	Vector vecTarget = m_hEnemy->BodyTarget(pev->origin) - m_hEnemy->pev->origin + m_vecEnemyLKP;
	// Retail leads the grenade only while the SEE_ENEMY condition (0x10) is
	// set: enemy velocity times target distance / 900 units per second.
	if (HasConditions(bits_COND_SEE_ENEMY))
	{
		const float flLeadTime = (vecTarget - pev->origin).Length() / 900.0f;
		vecTarget = vecTarget + m_hEnemy->pev->velocity * flLeadTime;
	}
	// Retail pushes speed=600 and gravity adjustment=1.5 before its throw
	// solver (0x10021250). The grenade's Spawn path uses gravity 1.5 too;
	// VecCheckToss(..., 0.5) produced a steep arc that landed short in-game.
	const Vector vecToss = VecCheckThrow(pev, GetGunPosition(), vecTarget, 600.0f, 1.5f);

	if (vecToss == g_vecZero)
	{
		m_fThrowGrenade = false;
		m_flNextGrenadeCheck = gpGlobals->time + 0.2f;
	}
	else
	{
		m_fThrowGrenade = true;
		m_vecTossVelocity = vecToss;
		m_flNextGrenadeCheck = gpGlobals->time + 0.3f;
	}
	return m_fThrowGrenade;
}

// Retail @0x100b2050 (Slot 82): Feind vorhanden und naeher als 48.
bool CHumanScientist::CheckMeleeAttack1(float flDot, float flDist)
{
	return m_hEnemy != nullptr && flDist < 48.0f;
}

void CHumanScientist::Precache()
{
	PrecacheModel("models/evil_scientist.mdl");
	PrecacheModel("models/shell.mdl");
	PrecacheModel("models/shotgunshell.mdl");
	PrecacheModel("models/humanskull.mdl");
	PrecacheModel("models/hgibs.mdl");
	PrecacheModel("sprites/zbeam5.spr");
	PrecacheModel("sprites/gibhuman.spr");
	PrecacheModel("sprites/gorebot.spr");
	PrecacheEvent(1, "events/monstershotgun.sc");

	PrecacheSound("weapons/gauss_fire1.wav");
	PrecacheSound("weapons/gauss_fire2.wav");
	PrecacheSound("weapons/gauss_charge.wav");
	PrecacheSound("debris/bustflesh1.wav");
	PrecacheSound("bandit/men_check_in.wav");
	PrecacheModel("sprites/gaussbeam1.spr");
	PrecacheModel("sprites/gausspark.spr");
	PrecacheModel("sprites/gorehuman.spr");
	PrecacheModel("sprites/gibhuman.spr");
	// Retail @0x100b1f90: Tod- und Schmerzgeraeusche
	static const char* const pSounds[] = {
		"gscientist/scientist_diebackwards.wav", "gscientist/scientist_dieforwards.wav", "gscientist/scientist_dieforwards2.wav",
		"gscientist/scientist_diesimple.wav", "gscientist/scientist_dieviolent.wav", "gscientist/scientist_dieheadshot.wav",
		"gscientist/hurtmask1.wav", "gscientist/hurtmask2.wav", "gscientist/hurtmask3.wav", "gscientist/hurtmask4.wav"};
	for (const char* pszSound : pSounds)
		PrecacheSound(pszSound);
	UTIL_PrecacheOther("weapon_SPchemicalgun");
	UTIL_PrecacheOther("chem_grenade");
}

// Retail @0x100b23d0: wirft je m_iThrowType eine von vier Chemie-Granaten (Schaden 20/30/40 nach Skill).
void CHumanScientist::ThrowChemGrenade()
{
	ChemParams params;
	params.iDamage = g_iSkillLevel == SKILL_MEDIUM ? 30 : (g_iSkillLevel == SKILL_HARD ? 40 : 20);
	params.iMix = 7;
	bool bContact = false;

	switch (m_iThrowType)
	{
	case 0:
		params.iType = CHEM_EXPLOSIVE;
		params.flBounce = 80;
		params.iViscosity = 4;
		break;
	case 1:
		params.iType = CHEM_EXPLOSIVE;
		params.flBounce = 30;
		params.iViscosity = 43;
		break;
	case 2:
		params.iType = CHEM_ACID;
		params.flBounce = 0;
		params.iViscosity = 100;
		bContact = true;
		break;
	default:
		params.iType = CHEM_EXPLOSIVE;
		params.flBounce = 20;
		params.iViscosity = 69;
		break;
	}

	if (RANDOM_LONG(0, 5) == 0)
		m_iThrowType = RANDOM_LONG(0, 3);

	CChemGrenade* pGrenade;
	if (bContact)
		pGrenade = CChemGrenade::ShootContact(pev, GetGunPosition(), m_vecTossVelocity, params);
	else
		pGrenade = CChemGrenade::ShootBouncing(pev, GetGunPosition(), m_vecTossVelocity, params); // Zuendzeit (int)(flBounce * 0.1) s im Erzeuger
	if (pGrenade)
		pGrenade->pev->gravity = 1.5f;
	DBG_LOG("EVILSCIENTIST %d ThrowChemGrenade chemical=%d contact=%d projectile=%d origin=(%.1f %.1f %.1f) velocity=(%.1f %.1f %.1f)",
		ENTINDEX(edict()), params.iType, bContact ? 1 : 0, pGrenade ? ENTINDEX(pGrenade->edict()) : 0,
		pGrenade ? pGrenade->pev->origin.x : 0.0f, pGrenade ? pGrenade->pev->origin.y : 0.0f, pGrenade ? pGrenade->pev->origin.z : 0.0f,
		m_vecTossVelocity.x, m_vecTossVelocity.y, m_vecTossVelocity.z);
}

// Retail @0x100b2690 (Slot 58)
void CHumanScientist::HandleAnimEvent(MonsterEvent_t* pEvent)
{
	DBG_LOG("EVILSCIENTIST %d HandleAnimEvent event=%d frame=%.1f seq=%d enemy=%s",
		ENTINDEX(edict()), pEvent->event, pev->frame, pev->sequence,
		m_hEnemy ? STRING(m_hEnemy->pev->classname) : "none");
	switch (pEvent->event)
	{
	case 1:
		ThrowChemGrenade();
		m_fThrowGrenade = false;
		m_flNextGrenadeCheck = gpGlobals->time + RANDOM_FLOAT(2.0f, 5.0f);
		break;
	case 4:
	case 5:
	{
		// Retail: Nahkampf per CheckTraceHullAttack (64 Einheiten, Schaden 10, DMG_SLASH) mit zufaelligem Rueckschlag.
		CBaseEntity* pHurt = CheckTraceHullAttack(64, 10, DMG_SLASH);
		if (pHurt)
		{
			// Retail @0x100b26d9..0x100b271d: erst z, dann x (RANDOM_LONG(0,7)-4).
			pHurt->pev->punchangle.z = (float)(RANDOM_LONG(0, 7) - 4);
			pHurt->pev->punchangle.x = (float)(RANDOM_LONG(0, 7) - 4);

			// Retail: bei Monstern Blutspur (Slot 15) und, wenn das Opfer lebt, Ton (Slot 137 @0x100b29d0).
			// Der Schaden fuer TraceBleed ist das Skill-Global 0x10136f4c = sk_xenomemelee_d (Init 0x1001ebc0).
			CBaseMonster* pMonster = pHurt->MyMonsterPointer();
			if (pMonster != nullptr)
			{
				// Retail @0x100b2733..0x100b27d5: TraceLine zwischen den
				// beiden BodyTarget-Punkten, danach Richtung =
				// Opfer-BodyTarget - eigenes BodyTarget, normalisiert.
				const Vector vecSource = BodyTarget(g_vecZero);
				const Vector vecTarget = pMonster->BodyTarget(g_vecZero);
				TraceResult trBleed;
				UTIL_TraceLine(vecSource, vecTarget, dont_ignore_monsters, pev->pContainingEntity, &trBleed);
				const Vector vecDir = (vecTarget - vecSource).Normalize();
				pMonster->TraceBleed(gSkillData.xenomeMeleeDamage, vecDir, &trBleed, DMG_SLASH);
				if (pMonster->IsAlive())
					EMIT_SOUND_DYN(pMonster->edict(), CHAN_VOICE, "debris/bustflesh1.wav", 0.3f, 2.0f, 0, 110);
			}
		}
		break;
	}
	default:
		// Retail @0x100b2816 ruft 0x100a9cb0 = CHumanBase::HandleAnimEvent
		// (Basisereignisse 2/3/4: Granate/Tritt), nicht CBaseMonster direkt.
		CHumanBase::HandleAnimEvent(pEvent);
		break;
	}
}

// Retail @0x100b2890 (Slot 136): Schmerzgeraeusch (hurtmask1-4), hoechstens alle 0,5..0,75 s, nicht in den Zustaenden
// keiner/liegend/Skript/Totstellen.
void CHumanScientist::PainSound()
{
	if (m_painTime > gpGlobals->time || !IsAlive())
		return;
	if (m_MonsterState == MONSTERSTATE_NONE || m_MonsterState == MONSTERSTATE_PRONE || m_MonsterState == MONSTERSTATE_SCRIPT ||
		m_MonsterState == MONSTERSTATE_PLAYDEAD)
		return;

	m_painTime = gpGlobals->time + RANDOM_FLOAT(0.5f, 0.75f);
	static const char* const pPainSounds[] = {"gscientist/hurtmask1.wav", "gscientist/hurtmask2.wav", "gscientist/hurtmask3.wav", "gscientist/hurtmask4.wav"};
	EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, pPainSounds[RANDOM_LONG(0, 3)], 1.0f, ATTN_NORM, 0, 100);
}

// Retail @0x100b2b20 (Slot 11): erst das Schmerzgeraeusch, dann der uebliche Schaden.
bool CHumanScientist::TakeDamage(entvars_t* pevInflictor, entvars_t* pevAttacker, float flDamage, int bitsDamageType)
{
	PainSound();
	return CHumanBase::TakeDamage(pevInflictor, pevAttacker, flDamage, bitsDamageType);
}

// Retail @0x100b2a00 (Slot 13): einmalig die Chemgun abwerfen (Koerpergruppe 3 -> 1), dann das uebliche Killed.
void CHumanScientist::Killed(entvars_t* pevAttacker, int iGib)
{
	if (m_bHasAmmo)
	{
		m_bHasAmmo = false;
		SetBodygroup(3, 1);
		Vector vecOrigin, vecAngles;
		GetAttachment(0, vecOrigin, vecAngles);
		CBaseEntity* pDrop = DropItem("weapon_SPchemicalgun", vecOrigin, vecAngles);
		if (pDrop != nullptr)
		{
			pDrop->pev->velocity = Vector(RANDOM_FLOAT(-100, 100), RANDOM_FLOAT(-100, 100), RANDOM_FLOAT(200, 300));
			pDrop->pev->avelocity = Vector(0, RANDOM_FLOAT(200, 400), 0);
		}
	}
	CHumanBase::Killed(pevAttacker, iGib);
}
