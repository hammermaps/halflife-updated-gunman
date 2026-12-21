//=========================================================
// monster_human_gunman - CFriendlyGunman. A friendly, talking, armed
// human ally ("Human Gunman Friendly" per the FGD) - Gunman
// Chronicles' equivalent of stock HL's CBarney, built the same way:
// a CTalkMonster subclass using the SDK's existing generic sentence-
// group system (TLK_ANSWER/TLK_QUESTION/etc., see talkmonster.h),
// except Gunman exposes all 19 sentence-group names as map keyvalues
// ("gn_*") instead of hardcoding them per monster type, plus two
// extra groups (gn_kill/gn_attack) the stock TLK_ enum has no slot
// for.
//
// Decompiled from gunman.dll: constructor @0x100ae360 (vtable
// 0x101009f0), Spawn @0x100ae1d0, Precache @0x100ae300, KeyValue
// @0x100ae750 (the field-name-to-offset mapping below was verified
// against the FGD's exact 21-keyvalue list, all present and in
// order), Save @0x100add00 (class name literal "CFriendlyGunman"),
// Classify @0x100adda0 (constant 3 = CLASS_HUMAN_PASSIVE, matching
// the FGD title "Human Gunman Friendly").
//
// Retail comparison coverage includes the custom idle/follow schedules,
// range-attack cache, hit/damage reactions, gun-drop, speech hooks and the
// monstershotgun.sc playback event. The Gunman-only gn_kill and gn_attack
// sentence groups are consumed by GetSchedule and AlertSound respectively.
//=========================================================

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "talkmonster.h"
#include "schedule.h"
#include "defaultai.h"
#include "weapons.h"
#include "soundent.h"
#include "dbg_log.h"
#include "player.h"

#define GUNMAN_AE_SHOOT 1

// Retail schedules from CFriendlyGunman::GetScheduleOfType @ 0x100af360:
// SCHED_TARGET_CHASE is the two-task Follow schedule; the custom idle
// schedule is selected only when CTalkMonster returned slIdleStand.
Task_t tlFriendlyGunmanFollow[] =
	{
		{TASK_MOVE_TO_TARGET_RANGE, 128.0f},
		{TASK_SET_SCHEDULE, (float)SCHED_TARGET_FACE},
	};

Schedule_t slFriendlyGunmanFollow[] =
	{
		{tlFriendlyGunmanFollow,
			ARRAYSIZE(tlFriendlyGunmanFollow),
			bits_COND_NEW_ENEMY | bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE |
				bits_COND_HEAR_SOUND | bits_COND_PROVOKED,
			bits_SOUND_DANGER,
			"Follow"},
	};

Task_t tlFriendlyGunmanIdleStand[] =
	{
		{TASK_STOP_MOVING, 0.0f},
		{TASK_SET_ACTIVITY, (float)ACT_IDLE},
		{TASK_WAIT, 2.0f},
		{TASK_TLK_HEADRESET, 0.0f},
	};

Schedule_t slFriendlyGunmanIdleStand[] =
	{
		{tlFriendlyGunmanIdleStand,
			ARRAYSIZE(tlFriendlyGunmanIdleStand),
			bits_COND_NEW_ENEMY | bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE |
				bits_COND_HEAR_SOUND | bits_COND_SMELL | bits_COND_PROVOKED,
			bits_SOUND_COMBAT | bits_SOUND_DANGER | bits_SOUND_MEAT |
				bits_SOUND_CARCASS | bits_SOUND_GARBAGE,
			"IdleStand"},
	};

class CFriendlyGunman : public CTalkMonster
{
public:
	int MonsterProfile() override { return 23; } // retail slot 59
	void Spawn() override;
	void Precache() override;
	int Classify() override { return CLASS_HUMAN_PASSIVE; }
	int ISoundMask() override;
	void AlertSound() override;
	void SetYawSpeed() override;
	void SetActivity(Activity NewActivity) override;
	void HandleAnimEvent(MonsterEvent_t* pEvent) override;
	bool TakeDamage(entvars_t* pevInflictor, entvars_t* pevAttacker, float flDamage, int bitsDamageType) override;
	void TraceAttack(entvars_t* pevAttacker, float flDamage, Vector vecDir, TraceResult* ptr, int bitsDamageType) override;
	bool CheckRangeAttack1(float flDot, float flDist) override;
	Schedule_t* GetScheduleOfType(int Type) override;
	Schedule_t* GetSchedule() override;
	void PainSound() override;
	void DeathSound() override;
	void Killed(entvars_t* pevAttacker, int iGib) override;
	void FollowerUse(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value);
	void DeclineFollowing() override;
	void TalkInit();
	void Shoot();

	// Retail ObjectCaps (vtable slot 5, 0x100ae400) returns 0x0a.
	int ObjectCaps() override
	{
		return FCAP_ACROSS_TRANSITION | FCAP_IMPULSE_USE;
	}

	bool KeyValue(KeyValueData* pkvd) override;

	bool Save(CSave& save) override;
	bool Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];
	CUSTOM_SCHEDULES;

private:
	int m_iHealthValue = 80;
	int m_iGunState = 1; // 1 = Drawn, 2 = None (per FGD; no "Holstered" choice for this variant)

	int m_iszTLK_ANSWER = 0;
	int m_iszTLK_QUESTION = 0;
	int m_iszTLK_IDLE = 0;
	int m_iszTLK_STARE = 0;
	int m_iszTLK_USE = 0;
	int m_iszTLK_UNUSE = 0;
	int m_iszTLK_STOP = 0;
	int m_iszTLK_NOSHOOT = 0;
	int m_iszTLK_HELLO = 0;
	int m_iszTLK_PLHURT1 = 0;
	int m_iszTLK_PLHURT2 = 0;
	int m_iszTLK_PLHURT3 = 0;
	int m_iszTLK_PHELLO = 0;
	int m_iszTLK_PIDLE = 0;
	int m_iszTLK_PQUESTION = 0;
	int m_iszTLK_SMELL = 0;
	int m_iszTLK_WOUND = 0;
	int m_iszTLK_MORTAL = 0;
	int m_iszTLK_KILL = 0;	 // Gunman-only extra sentence group (retail m_szGrp[18..19])
	int m_iszTLK_ATTACK = 0; // Gunman-only extra sentence group (retail m_szGrp[18..19])
	unsigned short m_usShotEvent = 0;
	bool m_bHasAmmo = true;
	float m_painTime = 0.0f;
	float m_checkAttackTime = 0.0f;
	bool m_bLastAttackCheck = false;
};
LINK_ENTITY_TO_CLASS(monster_human_gunman, CFriendlyGunman);

// Retail 0x100add60 registers exactly these two custom schedules for
// ScheduleFromName().  This is required when an active schedule is restored
// from a savegame by name.
DEFINE_CUSTOM_SCHEDULES(CFriendlyGunman)
{
	slFriendlyGunmanFollow,
	slFriendlyGunmanIdleStand,
};
IMPLEMENT_CUSTOM_SCHEDULES(CFriendlyGunman, CTalkMonster);

TYPEDESCRIPTION CFriendlyGunman::m_SaveData[] =
		{
			DEFINE_FIELD(CFriendlyGunman, m_painTime, FIELD_TIME),
			DEFINE_FIELD(CFriendlyGunman, m_checkAttackTime, FIELD_TIME),
			DEFINE_FIELD(CFriendlyGunman, m_bLastAttackCheck, FIELD_BOOLEAN),
			DEFINE_FIELD(CFriendlyGunman, m_bHasAmmo, FIELD_BOOLEAN),
			DEFINE_FIELD(CFriendlyGunman, m_iGunState, FIELD_INTEGER),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_ANSWER, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_QUESTION, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_IDLE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_STARE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_USE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_UNUSE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_STOP, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_NOSHOOT, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_HELLO, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_PLHURT1, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_PLHURT2, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_PLHURT3, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_PHELLO, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_PIDLE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_PQUESTION, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_SMELL, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_WOUND, FIELD_STRING),
		DEFINE_FIELD(CFriendlyGunman, m_iszTLK_MORTAL, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_KILL, FIELD_STRING),
			DEFINE_FIELD(CFriendlyGunman, m_iszTLK_ATTACK, FIELD_STRING),
	};

IMPLEMENT_SAVERESTORE(CFriendlyGunman, CTalkMonster);

bool CFriendlyGunman::KeyValue(KeyValueData* pkvd)
{
	if (FStrEq(pkvd->szKeyName, "healthvalue"))
	{
		m_iHealthValue = atoi(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gunstate"))
	{
		m_iGunState = atoi(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_answer"))
	{
		m_iszTLK_ANSWER = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_question"))
	{
		m_iszTLK_QUESTION = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_idle"))
	{
		m_iszTLK_IDLE = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	// Retail CFriendlyGunman::KeyValue @ 0x100ae8e2 jumps to the gn_idle
	// store (+0x30c, m_iszTLK_IDLE); m_iszTLK_STARE is never authored here either.
	else if (FStrEq(pkvd->szKeyName, "gn_stare"))
	{
		m_iszTLK_IDLE = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_use"))
	{
		m_iszTLK_USE = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_unuse"))
	{
		m_iszTLK_UNUSE = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_stop"))
	{
		m_iszTLK_STOP = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_noshoot"))
	{
		m_iszTLK_NOSHOOT = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_hello"))
	{
		m_iszTLK_HELLO = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_plhurt1"))
	{
		m_iszTLK_PLHURT1 = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_plhurt2"))
	{
		m_iszTLK_PLHURT2 = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_plhurt3"))
	{
		m_iszTLK_PLHURT3 = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_phello"))
	{
		m_iszTLK_PHELLO = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_pidle"))
	{
		m_iszTLK_PIDLE = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_pquestion"))
	{
		m_iszTLK_PQUESTION = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_smell"))
	{
		m_iszTLK_SMELL = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_wound"))
	{
		m_iszTLK_WOUND = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_mortal"))
	{
		m_iszTLK_MORTAL = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_kill"))
	{
		m_iszTLK_KILL = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_attack"))
	{
		m_iszTLK_ATTACK = ALLOC_STRING(pkvd->szValue);
		return true;
	}

	return CTalkMonster::KeyValue(pkvd);
}

// Retail TalkInit @ 0x100ae420 contains the same explicit cmp/je null check
// per sentence slot as CFriendlyUnarmed::TalkInit: an unset m_iszTLK_* stores
// NULL, not the non-null STRING(0) string-table base pointer.
static const char* GunmanTalkGroup(int iszString)
{
	return FStringNull(iszString) ? nullptr : STRING(iszString);
}

void CFriendlyGunman::TalkInit()
{
	CTalkMonster::TalkInit();

	// Retail TalkInit @ 0x100ae420 makes the two Gunman ally classes the
	// preferred conversation partners. The third entry intentionally remains
	// untouched, as it does in retail's process-wide CTalkMonster table.
	m_szFriends[0] = "monster_human_gunman";
	m_szFriends[1] = "monster_human_unarmed";

	m_szGrp[TLK_ANSWER] = GunmanTalkGroup(m_iszTLK_ANSWER);
	m_szGrp[TLK_QUESTION] = GunmanTalkGroup(m_iszTLK_QUESTION);
	m_szGrp[TLK_IDLE] = GunmanTalkGroup(m_iszTLK_IDLE);
	m_szGrp[TLK_STARE] = GunmanTalkGroup(m_iszTLK_STARE);
	m_szGrp[TLK_USE] = GunmanTalkGroup(m_iszTLK_USE);
	m_szGrp[TLK_UNUSE] = GunmanTalkGroup(m_iszTLK_UNUSE);
	m_szGrp[TLK_STOP] = GunmanTalkGroup(m_iszTLK_STOP);
	m_szGrp[TLK_NOSHOOT] = GunmanTalkGroup(m_iszTLK_NOSHOOT);
	m_szGrp[TLK_HELLO] = GunmanTalkGroup(m_iszTLK_HELLO);
	m_szGrp[TLK_PLHURT1] = GunmanTalkGroup(m_iszTLK_PLHURT1);
	m_szGrp[TLK_PLHURT2] = GunmanTalkGroup(m_iszTLK_PLHURT2);
	m_szGrp[TLK_PLHURT3] = GunmanTalkGroup(m_iszTLK_PLHURT3);
	m_szGrp[TLK_PHELLO] = GunmanTalkGroup(m_iszTLK_PHELLO);
	m_szGrp[TLK_PIDLE] = GunmanTalkGroup(m_iszTLK_PIDLE);
	m_szGrp[TLK_PQUESTION] = GunmanTalkGroup(m_iszTLK_PQUESTION);
	m_szGrp[TLK_SMELL] = GunmanTalkGroup(m_iszTLK_SMELL);
	m_szGrp[TLK_WOUND] = GunmanTalkGroup(m_iszTLK_WOUND);
	m_szGrp[TLK_MORTAL] = GunmanTalkGroup(m_iszTLK_MORTAL);
	m_szGrp[TLK_KILL] = GunmanTalkGroup(m_iszTLK_KILL);
	m_szGrp[TLK_ATTACK] = GunmanTalkGroup(m_iszTLK_ATTACK);
	m_voicePitch = 100;
}

void CFriendlyGunman::Spawn()
{
	Precache();

	SET_MODEL(ENT(pev), "models/gunmantrooper.mdl");
	UTIL_SetSize(pev, VEC_HUMAN_HULL_MIN, VEC_HUMAN_HULL_MAX);

	pev->solid = SOLID_SLIDEBOX;
	pev->movetype = MOVETYPE_STEP;
	m_bloodColor = BLOOD_COLOR_RED;
	pev->health = (float)m_iHealthValue;
	pev->view_ofs = Vector(0, 0, 50);
	m_flFieldOfView = VIEW_FIELD_WIDE;
	m_MonsterState = MONSTERSTATE_NONE;

	// Retail Spawn @ 0x100ae1d0 writes view_ofs (0,0,50) before SetSize and
	// MonsterInit (0x100ae2b5); capability 0x7c0 is written *after*
	// MonsterInit (0x100ae2c1), without bits_CAP_RANGE_ATTACK1 - StartMonster
	// adds RANGE_ATTACK1 later from the model's ACT_RANGE_ATTACK1 sequence.
	MonsterInit();
	m_afCapability = bits_CAP_HEAR | bits_CAP_TURN_HEAD | bits_CAP_DOORS_GROUP;
	SetUse(&CFriendlyGunman::FollowerUse);

	// gunstate 2 = "None" (no visible weapon), body 1; otherwise drawn, body 0.
	SetBodygroup(1, m_iGunState == 2 ? 1 : 0);
	// Retail never writes m_bHasAmmo in Spawn (see finding note); keep the
	// sensible gunstate-derived value for the drop path.
	m_bHasAmmo = m_iGunState != 2;
}

void CFriendlyGunman::SetYawSpeed()
{
	// CBaseMonster deliberately provides a no-op default. Without a class
	// override the scripted route updates ideal_yaw, but ChangeYaw() cannot
	// rotate the Gunman before it moves.
	pev->yaw_speed = (m_Activity == ACT_RUN) ? 90 : 70;
}

void CFriendlyGunman::FollowerUse(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value)
{
	DBG_LOG("GUNMAN %d FollowerUse useTime=%.2f now=%.2f grp_use=%s",
		ENTINDEX(edict()), m_useTime, gpGlobals->time,
		m_szGrp[TLK_USE] ? m_szGrp[TLK_USE] : "none");
	// Retail CFriendlyGunman::FollowerUse @ 0x100af550 does not enter the
	// generic StartFollowing/StopFollowing path. After the normal use-time
	// gate it dispatches its virtual DeclineFollowing slot.
	if (m_useTime <= gpGlobals->time)
		DeclineFollowing();
}

void CFriendlyGunman::DeclineFollowing()
{
	DBG_LOG("GUNMAN %d DeclineFollowing grp_use=%s",
		ENTINDEX(edict()), m_szGrp[TLK_USE] ? m_szGrp[TLK_USE] : "none");
	// Retail virtual slot +0x22c @ 0x100af570 plays the configured use group.
	PlaySentence(m_szGrp[TLK_USE], 2.0f, VOL_NORM, ATTN_NORM);
}

int CFriendlyGunman::ISoundMask()
{
	// Retail vtable slot 111 (0x100add90) returns 0x7f exactly: this NPC
	// listens to every category the GoldSrc sound system exposes.
	return bits_SOUND_COMBAT | bits_SOUND_WORLD | bits_SOUND_PLAYER |
		bits_SOUND_CARCASS | bits_SOUND_MEAT | bits_SOUND_DANGER | bits_SOUND_GARBAGE;
}

void CFriendlyGunman::AlertSound()
{
	// Retail 0x100addb0 plays the map-configured gn_attack group whenever
	// this ally obtains an enemy and is permitted to speak.
	if (m_hEnemy != nullptr && FOkToSpeak())
		PlaySentence(m_szGrp[TLK_ATTACK], RANDOM_FLOAT(2.8f, 3.2f), VOL_NORM, ATTN_IDLE);
}

// BUG FIX (2026-09-05, live gameplay report): "die gunman ... in einer
// wartenden Animation ... beenden diese und beginnen von vorne" - this
// NPC is commonly puppeted by scripted_sequence "waiting"/idle-pose
// loops across this project's maps (e.g. mayan1's self-retriggering
// "fart1" scripted_sequence, m_iszPlay="onground#idle", a named,
// non-ACT_IDLE-tagged sequence). Without this override, CBaseMonster's
// default SetActivity(ACT_IDLE) (called by the default AI schedule
// between scripted waypoints, even for an otherwise full combat/talk
// monster) stomps pev->sequence mid-animation, cutting the wait pose
// short and restarting it from frame 0 - exactly the reported symptom.
// Same root cause and fix as CFurniture/CGenericMonster/CRenesaur/
// CAIGirl (see findings/entities and the
// feedback-setactivity-act-idle-stomps-scripted-sequence memory note).
// Normal combat/talk activity switching outside scripted segments is
// unaffected.
//
// Nachtrag 2026-09-06 (Live-Report "gunman haben wieder das gleiche
// Animationsproblem"): mayan1's "fart1" scripted_sequence retriggert
// sich selbst (target==targetname). CCineMonster::Use() (scripted.cpp)
// startet eine bereits bekannte Zielentity dabei NIE sofort neu, sondern
// immer mit 0.05s Verzoegerung (Stock-SDK-Verhalten, unveraendert) - in
// dieser kurzen Luecke ist m_pCine bereits null, obwohl die Figur
// eigentlich weiter "im Skript" wartet. Der reine m_pCine-Check greift
// dort nicht mehr durch, der Sprung war zurueck. Anders als bei
// CFurniture (siehe [[feedback-setactivity-guard-per-class-only]]) darf
// der Guard hier NICHT unbedingt gemacht werden - CFriendlyGunman ist
// ein echtes, dauerhaft eigenstaendig laufendes KI-/Talk-Monster
// (Follower, Kampf, echte ACT_IDLE-Sequenzen), ein unbedingtes Abfangen
// wuerde jede normale Idle-Aktivitaetsumschaltung ausserhalb von Cines
// kaputt machen. Stattdessen ueberbrueckt m_flCineGraceEnd
// (basemonster.h, von CineCleanup() gesetzt) genau die 0.05s-Luecke,
// ohne echtes freies Verhalten zu beeinflussen.
void CFriendlyGunman::SetActivity(Activity NewActivity)
{
	const bool scriptOwnsSequence = m_pCine != nullptr && (NewActivity == ACT_IDLE || NewActivity == ACT_RESET);
	const bool scriptRetriggerPending = m_pCine == nullptr && gpGlobals->time < m_flCineGraceEnd;
	if (scriptOwnsSequence || scriptRetriggerPending)
	{
		m_Activity = NewActivity;
		m_IdealActivity = NewActivity;
		return;
	}
	CTalkMonster::SetActivity(NewActivity);
}

void CFriendlyGunman::Precache()
{
	PrecacheModel("models/gunmantrooper.mdl");
	m_usShotEvent = PrecacheEvent(1, "events/monstershotgun.sc");
	PrecacheModel("sprites/gorehuman.spr");
	PrecacheModel("sprites/gibhuman.spr");

	PrecacheSound("barney/ba_pain1.wav");
	PrecacheSound("barney/ba_pain2.wav");
	PrecacheSound("barney/ba_pain3.wav");
	PrecacheSound("barney/ba_die1.wav");
	PrecacheSound("barney/ba_die2.wav");
	PrecacheSound("barney/ba_die3.wav");
	PrecacheSound("weapons/sbarrel1.wav");

	TalkInit();
	CTalkMonster::Precache();
}

void CFriendlyGunman::HandleAnimEvent(MonsterEvent_t* pEvent)
{
	switch (pEvent->event)
	{
	case GUNMAN_AE_SHOOT:
		// Retail 0x100adfe0 emits the report from the animation event, before
		// calling Shoot().  Keeping it here also prevents direct Shoot() uses
		// from producing an unintended second report.
		EMIT_SOUND_DYN(ENT(pev), CHAN_WEAPON, "weapons/sbarrel1.wav", 1.0f, ATTN_NORM, 0, 100);
		Shoot();
		break;
	default:
		CTalkMonster::HandleAnimEvent(pEvent);
		break;
	}
}

bool CFriendlyGunman::TakeDamage(entvars_t* pevInflictor, entvars_t* pevAttacker, float flDamage, int bitsDamageType)
{
	// Retail CFriendlyGunman::TakeDamage @ 0x100aeea0 has the same
	// player-friendly-fire escalation as Barney, except it does not retain
	// Barney's unused m_flPlayerDamage counter.
	const bool result = CTalkMonster::TakeDamage(pevInflictor, pevAttacker, flDamage, bitsDamageType);
	if (!IsAlive() || pev->deadflag == DEAD_DYING)
		return result;

	if (m_MonsterState != MONSTERSTATE_PRONE && (pevAttacker->flags & FL_CLIENT) != 0)
	{
		if (m_hEnemy == nullptr)
		{
			if (HasMemory(bits_MEMORY_SUSPICIOUS) || IsFacing(pevAttacker, pev->origin))
			{
				PlaySentence(m_szGrp[TLK_NOSHOOT], 4.0f, VOL_NORM, ATTN_NORM);
				Remember(bits_MEMORY_PROVOKED);
				StopFollowing(true);
			}
			else
			{
				PlaySentence(m_szGrp[TLK_NOSHOOT], 4.0f, VOL_NORM, ATTN_NORM);
				Remember(bits_MEMORY_SUSPICIOUS);
			}
		}
		else if (!m_hEnemy->IsPlayer() && pev->deadflag == DEAD_NO)
		{
			PlaySentence(m_szGrp[TLK_NOSHOOT], 4.0f, VOL_NORM, ATTN_NORM);
		}
	}

	return result;
}

void CFriendlyGunman::TraceAttack(entvars_t* pevAttacker, float flDamage, Vector vecDir, TraceResult* ptr, int bitsDamageType)
{
	// Retail CFriendlyGunman::TraceAttack @ 0x100af1a0: the torso takes
	// half bullet/slash/blast damage; hitgroup 10 is armour which absorbs
	// 20 bullet/slash/club damage and is then reported as a head hit.
	switch (ptr->iHitgroup)
	{
	case HITGROUP_CHEST:
	case HITGROUP_STOMACH:
		if ((bitsDamageType & (DMG_BULLET | DMG_SLASH | DMG_BLAST)) != 0)
			flDamage *= 0.5f;
		break;

	case 10:
		if ((bitsDamageType & (DMG_BULLET | DMG_SLASH | DMG_CLUB)) != 0)
		{
			flDamage -= 20.0f;
			if (flDamage <= 0.0f)
			{
				UTIL_Ricochet(ptr->vecEndPos, 1.0f);
				flDamage = 0.01f;
			}
		}
		ptr->iHitgroup = HITGROUP_HEAD;
		break;
	}

	CTalkMonster::TraceAttack(pevAttacker, flDamage, vecDir, ptr, bitsDamageType);
}

void CFriendlyGunman::PainSound()
{
	// Retail vtable slot 136 (0x100af000): a 0.5--0.75 second throttle
	// followed by one of the three precached Barney pain sounds.
	if (gpGlobals->time < m_painTime)
		return;

	m_painTime = gpGlobals->time + RANDOM_FLOAT(0.5f, 0.75f);
	switch (RANDOM_LONG(0, 2))
	{
	case 0:
		EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "barney/ba_pain1.wav", 1.0f, ATTN_NORM, 0, GetVoicePitch());
		break;
	case 1:
		EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "barney/ba_pain2.wav", 1.0f, ATTN_NORM, 0, GetVoicePitch());
		break;
	case 2:
		EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "barney/ba_pain3.wav", 1.0f, ATTN_NORM, 0, GetVoicePitch());
		break;
	}
}

void CFriendlyGunman::DeathSound()
{
	// Retail vtable slot 133 (0x100af0f0).
	switch (RANDOM_LONG(0, 2))
	{
	case 0:
		EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "barney/ba_die1.wav", 1.0f, ATTN_NORM, 0, GetVoicePitch());
		break;
	case 1:
		EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "barney/ba_die2.wav", 1.0f, ATTN_NORM, 0, GetVoicePitch());
		break;
	case 2:
		EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "barney/ba_die3.wav", 1.0f, ATTN_NORM, 0, GetVoicePitch());
		break;
	}
}

void CFriendlyGunman::Killed(entvars_t* pevAttacker, int iGib)
{
	// Retail vtable slot 13 (0x100af240) drops the shotgun only while its
	// weapon is visible, hides the bodygroup first, and applies these exact
	// randomized linear/angular velocities to the dropped entity.
	if (m_bHasAmmo)
	{
		m_bHasAmmo = false;
		SetBodygroup(1, 1);

		Vector vecGunPos;
		Vector vecGunAngles;
		GetAttachment(0, vecGunPos, vecGunAngles);

		if (CBaseEntity* pGun = DropItem("weapon_shotgun", vecGunPos, vecGunAngles))
		{
			pGun->pev->velocity = Vector(
				RANDOM_FLOAT(-48.0f, 48.0f), RANDOM_FLOAT(-48.0f, 48.0f), RANDOM_FLOAT(100.0f, 200.0f));
			pGun->pev->avelocity = Vector(0.0f, RANDOM_FLOAT(100.0f, 200.0f), 0.0f);
		}
	}

	SetUse(nullptr);
	CTalkMonster::Killed(pevAttacker, iGib);
}

bool CFriendlyGunman::CheckRangeAttack1(float flDot, float flDist)
{
	// Retail CFriendlyGunman::CheckRangeAttack1 @ 0x100ade50 gates the
	// shotgun schedule on a cached line-of-sight result.  The base SDK
	// check has no cache, so its condition remains true every AI tick and
	// causes a permanent range-attack loop.
	if (!m_hEnemy || flDist > 1024.0f || flDot < 0.5f)
		return false;

	if (gpGlobals->time > m_checkAttackTime)
	{
		const Vector vecShootOrigin = pev->origin + Vector(0, 0, 55);
		const Vector vecShootTarget =
			(m_hEnemy->BodyTarget(vecShootOrigin) - m_hEnemy->pev->origin) + m_vecEnemyLKP;

		TraceResult tr;
		UTIL_TraceLine(vecShootOrigin, vecShootTarget, dont_ignore_monsters, ENT(pev), &tr);
		m_bLastAttackCheck = tr.flFraction == 1.0f ||
			(tr.pHit != nullptr && CBaseEntity::Instance(tr.pHit) == m_hEnemy);
		m_checkAttackTime = gpGlobals->time + 1.5f;
	}

	return m_bLastAttackCheck;
}

Schedule_t* CFriendlyGunman::GetScheduleOfType(int Type)
{
	if (Type == SCHED_IDLE_STAND)
	{
		Schedule_t* pSchedule = CTalkMonster::GetScheduleOfType(Type);
		return pSchedule == slIdleStand ? slFriendlyGunmanIdleStand : pSchedule;
	}

	if (Type == SCHED_TARGET_CHASE)
		return slFriendlyGunmanFollow;

	return CTalkMonster::GetScheduleOfType(Type);
}

Schedule_t* CFriendlyGunman::GetSchedule()
{
	// Retail CFriendlyGunman::GetSchedule @ 0x100af3b0 is the ally/talk
	// state machine: danger interrupts first, then damage and follow state
	// are resolved before falling back to CTalkMonster.
	if (HasConditions(bits_COND_HEAR_SOUND))
	{
		CSound* pSound = PBestSound();
		if (pSound && (pSound->m_iType & bits_SOUND_DANGER))
			return GetScheduleOfType(SCHED_TAKE_COVER_FROM_BEST_SOUND);
	}

	if (HasConditions(bits_COND_ENEMY_DEAD) && FOkToSpeak() && !FStringNull(m_iszTLK_KILL))
		PlaySentence(m_szGrp[TLK_KILL], 4.0f, VOL_NORM, ATTN_NORM);

	// Retail 0x100af3b0 (disassembly):
	// - state 2 (COMBAT, handler 0x100af431): ENEMY_DEAD -> base; else
	//   NEW_ENEMY+LIGHT_DAMAGE -> SMALL_FLINCH; else HEAVY_DAMAGE ->
	//   TAKE_COVER_FROM_ENEMY; otherwise base.
	// - states 1 (IDLE) and 3 (ALERT) share handler 0x100af475: LIGHT or
	//   HEAVY damage -> SMALL_FLINCH; then enemy/follow/client-push/smell.
	// The earlier port treated ALERT as COMBAT's new-enemy branch; corrected
	// from the two state handlers in the binary.
	switch (m_MonsterState)
	{
	case MONSTERSTATE_COMBAT:
		if (HasConditions(bits_COND_ENEMY_DEAD))
			return CBaseMonster::GetSchedule();
		if (HasAllConditions(bits_COND_NEW_ENEMY | bits_COND_LIGHT_DAMAGE))
			return GetScheduleOfType(SCHED_SMALL_FLINCH);
		if (HasConditions(bits_COND_HEAVY_DAMAGE))
			return GetScheduleOfType(SCHED_TAKE_COVER_FROM_ENEMY);
		break;

	case MONSTERSTATE_IDLE:
	case MONSTERSTATE_ALERT:
		if (HasConditions(bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE))
			return GetScheduleOfType(SCHED_SMALL_FLINCH);

		if (m_hEnemy == nullptr && IsFollowing())
		{
			if (m_hTargetEnt == nullptr || !m_hTargetEnt->IsAlive())
			{
				StopFollowing(false);
				break;
			}
			if (HasConditions(bits_COND_CLIENT_PUSH))
				return GetScheduleOfType(SCHED_MOVE_AWAY_FOLLOW);
			return GetScheduleOfType(SCHED_TARGET_FACE);
		}

		if (HasConditions(bits_COND_CLIENT_PUSH))
			return GetScheduleOfType(SCHED_MOVE_AWAY);

		TrySmellTalk();
		break;
	}

	return CTalkMonster::GetSchedule();
}

void CFriendlyGunman::Shoot()
{
	if (!m_hEnemy)
		return;

	Vector vecShootOrigin = GetGunPosition();
	// Retail 0x100ae030 calls the shared FUN_1002d200 aim helper instead of
	// base ShootAtEnemy. Its else branch equals ShootAtEnemy (BodyTarget offset
	// + m_vecEnemyLKP - origin); its extra branch triggers when the enemy is
	// the player and CBasePlayer::m_pVehicle (+0x270) is set: BodyTarget plus
	// random jitter [-32,32]/[-32,32]/[0,64], normalized.
	Vector vecShootDir = ShootAtEnemy(vecShootOrigin);
	if (m_hEnemy->IsPlayer())
	{
		CBaseEntity* pEnemyEnt = m_hEnemy;
		CBasePlayer* pPlayer = static_cast<CBasePlayer*>(pEnemyEnt);
		if (pPlayer->m_pVehicle != nullptr)
		{
			vecShootDir = pEnemyEnt->BodyTarget(vecShootOrigin) - vecShootOrigin;
			vecShootDir.x += RANDOM_LONG(-32, 32);
			vecShootDir.y += RANDOM_LONG(-32, 32);
			vecShootDir.z += RANDOM_LONG(0, 64);
			vecShootDir = vecShootDir.Normalize();
		}
	}
	// Retail calls UTIL_MakeVectors(pev->angles) at 0x100ae098 before the event
	// and FireBullets. FireBullets applies spread on gpGlobals->v_right/v_up,
	// so omitting this used stale basis vectors from the previous AI tick.
	UTIL_MakeVectors(pev->angles);
	// Retail 0x100ae030 calls pfnGetAttachment(edict, 0, &origin, NULL) and
	// passes that attachment-0 origin as the event origin, while the event
	// "angles" argument is the normalized shoot direction vecShootDir
	// (Ghidra 0x100ae030: origin=auStack_28, angles=&fStack_40; stack map
	// 0x100ae0dc/0x100ae103/0x100ae10d). It plays the registered NPC-shotgun
	// event reliably before applying the server-side pellets.
	Vector vecMuzzleOrigin, vecMuzzleAngles;
	GetAttachment(0, vecMuzzleOrigin, vecMuzzleAngles);
	PLAYBACK_EVENT_FULL(FEV_RELIABLE, edict(), m_usShotEvent, 0.0f,
		vecMuzzleOrigin, vecShootDir, 0.0f, 0.0f, 0, 0, 0, 0);
	// Retail FUN_100ae030: 3 pellets, 0.13053-radian spread and 4096 range.
	FireBullets(3, vecShootOrigin, vecShootDir, Vector(0.13053f, 0.13053f, 0), 4096,
		BULLET_PLAYER_BUCKSHOT, 0, gSkillData.gunmanBuckshotDamage);
	pev->effects |= EF_MUZZLEFLASH;
	m_cAmmoLoaded--;

	// Retail updates blending controller zero from the final shot direction.
	Vector angDir = UTIL_VecToAngles(vecShootDir);
	SetBlending(0, angDir.x);
}
