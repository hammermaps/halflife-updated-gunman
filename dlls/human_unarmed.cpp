//=========================================================
// monster_human_unarmed - CFriendlyUnarmed. A friendly, talking human
// NPC without a combat role ("Unarmed Gunman" per the FGD) - the
// unarmed sibling of monster_human_gunman (see human_gunman.cpp for
// the shared CTalkMonster/generic-sentence-group background; this
// class follows the exact same pattern).
//
// Decompiled from gunman.dll: constructor @0x100afe10 (vtable
// 0x10100c28), Spawn @0x100af6a0, Precache @0x100af7d0, KeyValue
// @0x100af800 (all 21 field offsets re-verified fresh this session,
// not assumed identical to CFriendlyGunman's layout even though the
// keyvalue set and semantics turned out to match), Save @0x100af5f0
// (class name literal "CFriendlyUnarmed"), Classify @0x100af650
// (constant 3 = CLASS_HUMAN_PASSIVE, same as CFriendlyGunman).
//
// Confirmed differences from CFriendlyGunman found by re-decompiling
// rather than assuming symmetry:
// - Model is "models/gunmantrooper_ng.mdl" ("no gun" variant) instead
//   of "models/gunmantrooper.mdl".
// - No "healthvalue" keyvalue at all - pev->health is a hardcoded
//   80.0 constant in Spawn().
// - gunstate is a 3-way FGD choice here (0=Holstered/1=Drawn/2=None,
//   vs. CFriendlyGunman's 2-way 1=Drawn/2=None) but the compiled Spawn
//   only branches on ==2: bodygroup 1 becomes 2 when gunstate==2,
//   0 otherwise - Holstered(0) and Drawn(1) compile to the *same*
//   body index (weapon visibility is apparently handled by animation/
//   sequence choice, not a body swap, for those two states).
// - Two extra SetBodygroup(0, 0) / SetBodygroup(2, 0) calls not
//   present in CFriendlyGunman's Spawn.
//
// Simplified relative to the original, same rationale as
// CFriendlyGunman (see human_gunman.cpp's file header): no custom
// Schedule_t/Task_t tables, no ranged-attack implementation (this
// variant's FGD title and "unarmed" naming both suggest no combat
// role, and no ranged-attack evidence was found in the decompiled
// Spawn - unlike CFriendlyGunman it does not set
// bits_CAP_RANGE_ATTACK1). gn_kill/gn_attack are parsed and stored in
// retail's extra m_szGrp slots (TLK_KILL/TLK_ATTACK) but Unarmed inherits no
// schedule that plays them.
//=========================================================

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "talkmonster.h"
#include "schedule.h"
#include "weapons.h"
#include "soundent.h"
#include "dbg_log.h"

class CFriendlyUnarmed : public CTalkMonster
{
public:
	void Spawn() override;
	void Precache() override;
	// Retail CFriendlyUnarmed::ObjectCaps @ 0x100afea0 returns 0x0a.
	int ObjectCaps() override { return FCAP_ACROSS_TRANSITION | FCAP_IMPULSE_USE; }
	int Classify() override { return CLASS_HUMAN_PASSIVE; }
	void SetYawSpeed() override;
	void FollowerUse(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value);
	void DeclineFollowing() override;
	void Killed(entvars_t* pevAttacker, int iGib) override;
	void TalkInit();

	bool KeyValue(KeyValueData* pkvd) override;

	bool Save(CSave& save) override;
	bool Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];

private:
	int m_iGunState = 0; // 0 = Holstered, 1 = Drawn, 2 = None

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
};
LINK_ENTITY_TO_CLASS(monster_human_unarmed, CFriendlyUnarmed);

TYPEDESCRIPTION CFriendlyUnarmed::m_SaveData[] =
		{
			DEFINE_FIELD(CFriendlyUnarmed, m_iGunState, FIELD_INTEGER),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_ANSWER, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_QUESTION, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_IDLE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_STARE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_USE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_UNUSE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_STOP, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_NOSHOOT, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_HELLO, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_PLHURT1, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_PLHURT2, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_PLHURT3, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_PHELLO, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_PIDLE, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_PQUESTION, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_SMELL, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_WOUND, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_MORTAL, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_KILL, FIELD_STRING),
			DEFINE_FIELD(CFriendlyUnarmed, m_iszTLK_ATTACK, FIELD_STRING),
		};

IMPLEMENT_SAVERESTORE(CFriendlyUnarmed, CTalkMonster);

bool CFriendlyUnarmed::KeyValue(KeyValueData* pkvd)
{
	if (FStrEq(pkvd->szKeyName, "gunstate"))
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
	// Retail KeyValue @ 0x100af93e jumps to the same store as gn_idle
	// (+0x2f4, m_iszTLK_IDLE); m_iszTLK_STARE (+0x2f8) is never authored.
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
	// Retail maps gn_plhurt1, gn_plhurt2 and gn_plhurt3 all to the same
	// field at +0x310 (m_iszTLK_PLHURT1); m_iszTLK_PLHURT2/3 stay in SaveData but
	// are never authored for this class.
	else if (FStrEq(pkvd->szKeyName, "gn_plhurt2"))
	{
		m_iszTLK_PLHURT1 = ALLOC_STRING(pkvd->szValue);
		return true;
	}
	else if (FStrEq(pkvd->szKeyName, "gn_plhurt3"))
	{
		m_iszTLK_PLHURT1 = ALLOC_STRING(pkvd->szValue);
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

// Retail TalkInit @ 0x100afeb0 writes a null pointer into m_szGrp when the
// corresponding m_iszTLK_* string index is zero (explicit cmp/je per slot);
// stock STRING(0) would instead yield the non-null string-table base pointer.
static const char* UnarmedTalkGroup(int iszString)
{
	return FStringNull(iszString) ? nullptr : STRING(iszString);
}

void CFriendlyUnarmed::TalkInit()
{
	CTalkMonster::TalkInit();

	// Retail TalkInit @ 0x100afeb0 aliases this pair for the shared
	// TalkMonster implementation and uses the fixed human voice pitch.
	m_szFriends[0] = "monster_human_unarmed";
	m_szFriends[1] = "monster_human_gunman";

	m_szGrp[TLK_ANSWER] = UnarmedTalkGroup(m_iszTLK_ANSWER);
	m_szGrp[TLK_QUESTION] = UnarmedTalkGroup(m_iszTLK_QUESTION);
	m_szGrp[TLK_IDLE] = UnarmedTalkGroup(m_iszTLK_IDLE);
	m_szGrp[TLK_STARE] = UnarmedTalkGroup(m_iszTLK_STARE);
	m_szGrp[TLK_USE] = UnarmedTalkGroup(m_iszTLK_USE);
	m_szGrp[TLK_UNUSE] = UnarmedTalkGroup(m_iszTLK_UNUSE);
	m_szGrp[TLK_STOP] = UnarmedTalkGroup(m_iszTLK_STOP);
	m_szGrp[TLK_NOSHOOT] = UnarmedTalkGroup(m_iszTLK_NOSHOOT);
	m_szGrp[TLK_HELLO] = UnarmedTalkGroup(m_iszTLK_HELLO);
	m_szGrp[TLK_PLHURT1] = UnarmedTalkGroup(m_iszTLK_PLHURT1);
	m_szGrp[TLK_PLHURT2] = UnarmedTalkGroup(m_iszTLK_PLHURT2);
	m_szGrp[TLK_PLHURT3] = UnarmedTalkGroup(m_iszTLK_PLHURT3);
	m_szGrp[TLK_PHELLO] = UnarmedTalkGroup(m_iszTLK_PHELLO);
	m_szGrp[TLK_PIDLE] = UnarmedTalkGroup(m_iszTLK_PIDLE);
	m_szGrp[TLK_PQUESTION] = UnarmedTalkGroup(m_iszTLK_PQUESTION);
	m_szGrp[TLK_SMELL] = UnarmedTalkGroup(m_iszTLK_SMELL);
	m_szGrp[TLK_WOUND] = UnarmedTalkGroup(m_iszTLK_WOUND);
	m_szGrp[TLK_MORTAL] = UnarmedTalkGroup(m_iszTLK_MORTAL);
	m_szGrp[TLK_KILL] = UnarmedTalkGroup(m_iszTLK_KILL);
	m_szGrp[TLK_ATTACK] = UnarmedTalkGroup(m_iszTLK_ATTACK);
	m_voicePitch = 100;
}

void CFriendlyUnarmed::Spawn()
{
	Precache();

	SET_MODEL(ENT(pev), "models/gunmantrooper_ng.mdl");
	UTIL_SetSize(pev, VEC_HUMAN_HULL_MIN, VEC_HUMAN_HULL_MAX);

	pev->solid = SOLID_SLIDEBOX;
	pev->movetype = MOVETYPE_STEP;
	m_bloodColor = BLOOD_COLOR_RED;
	pev->health = 80;
	pev->view_ofs = Vector(0, 0, 50);
	m_flFieldOfView = VIEW_FIELD_WIDE;
	m_MonsterState = MONSTERSTATE_NONE;

	m_afCapability = bits_CAP_HEAR | bits_CAP_TURN_HEAD | bits_CAP_DOORS_GROUP;

	// Retail Spawn @ 0x100af6a0 writes health 80.0 and view_ofs (0,0,50)
	// before calling MonsterInit (0x100af78d); no post-MonsterInit restore.
	MonsterInit();

	SetBodygroup(0, 0);
	// Holstered(0) and Drawn(1) share body index 0 in the original -
	// weapon visibility for those two states is handled elsewhere
	// (animation/sequence), not by this bodygroup.
	SetBodygroup(1, m_iGunState == 2 ? 2 : 0);
	SetBodygroup(2, 0);
	// Retail Spawn @ 0x100af7c1 installs FollowerUse after the three bodygroups.
	SetUse(&CFriendlyUnarmed::FollowerUse);
}

void CFriendlyUnarmed::SetYawSpeed()
{
	// See CFriendlyGunman: the base implementation is a no-op, so scripted
	// movement needs an explicit turn rate to face its route.
	pev->yaw_speed = (m_Activity == ACT_RUN) ? 90 : 70;
}

void CFriendlyUnarmed::FollowerUse(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value)
{
	DBG_LOG("UNARMED %d FollowerUse useTime=%.2f now=%.2f grp_use=%s",
		ENTINDEX(edict()), m_useTime, gpGlobals->time,
		m_szGrp[TLK_USE] ? m_szGrp[TLK_USE] : "none");
	// Retail @ 0x100b0200 only observes the scripted-sentence use lock; it
	// never enters CTalkMonster's generic follow/unfollow implementation.
	if (m_useTime <= gpGlobals->time)
		DeclineFollowing();
}

void CFriendlyUnarmed::DeclineFollowing()
{
	DBG_LOG("UNARMED %d DeclineFollowing grp_use=%s",
		ENTINDEX(edict()), m_szGrp[TLK_USE] ? m_szGrp[TLK_USE] : "none");
	// Retail virtual slot +0x22c @ 0x100b0220. This is deliberately the
	// configured use group, not the stock decline/follow response.
	PlaySentence(m_szGrp[TLK_USE], 2.0f, VOL_NORM, ATTN_NORM);
}

void CFriendlyUnarmed::Killed(entvars_t* pevAttacker, int iGib)
{
	// Retail slot 13 @ 0x100b01e0 clears the Use callback (this+0x18) before
	// invoking CTalkMonster::Killed, so a dead scripted civilian does not
	// keep the FollowerUse handler installed during the base death transition.
	SetUse(NULL);
	CTalkMonster::Killed(pevAttacker, iGib);
}

void CFriendlyUnarmed::Precache()
{
	PrecacheModel("models/gunmantrooper_ng.mdl");

	TalkInit();
	CTalkMonster::Precache();
}
