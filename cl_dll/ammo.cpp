/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
//
// Ammo.cpp
//
// implementation of CHudAmmo class
//

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "pm_shared.h"
#include "com_model.h"
#include "triangleapi.h"

#include <string.h>
#include <stdio.h>

#include "ammohistory.h"
#include "vgui_TeamFortressViewport.h"

// Werte der SliderX-Usermessage, abgelegt im Handler (hud.cpp, Retail FUN_10023780,
// dort je Eintrag im Feld +0x130). Index ist die Weapon-ID des Cust-Items.
extern int g_rgSliderValues[48];

static const char* CustomCommandForEntry(const WEAPON* pWeapon, char* pszOut, int iOutSize);
static bool CustomNameMatches(const char* pszCustomName, const char* pszKeyword);
static const char* CustomKeywordForWeapon(const char* pszWeapon);

WEAPON* gpActiveSel; // NULL means off, 1 means just the menu bar, otherwise
					 // this points to the active weapon menu item
WEAPON* gpLastSel;	 // Last weapon menu selection

client_sprite_t* GetSpriteList(client_sprite_t* pList, const char* psz, int iRes, int iCount);

WeaponsResource gWR;

int g_weaponselect = 0;

void WeaponsResource::LoadAllWeaponSprites()
{
	for (int i = 0; i < MAX_WEAPONS; i++)
	{
		if (0 != rgWeapons[i].iId)
			LoadWeaponSprites(&rgWeapons[i]);
	}
}

int WeaponsResource::CountAmmo(int iId)
{
	if (iId < 0)
		return 0;

	return riAmmo[iId];
}

bool WeaponsResource::HasAmmo(WEAPON* p)
{
	if (!p)
		return false;

	// weapons with no max ammo can always be selected
	if (p->iMax1 == -1)
		return true;

	return (p->iAmmoType == -1) || p->iClip > 0 || 0 != CountAmmo(p->iAmmoType) || 0 != CountAmmo(p->iAmmo2Type) || (p->iFlags & WEAPON_FLAGS_SELECTONEMPTY) != 0;
}


void WeaponsResource::LoadWeaponSprites(WEAPON* pWeapon)
{
	int i, iRes;

	// Aufloesungswahl: die Geometrie des Chem-Panels (Retail FUN_10025c30:
	// Labelzelle 80x20 bei 640 Breite, Balken 160 px daneben) passt nur mit
	// den 320er-Zellen auf den Schirm. Deshalb 640er-Zellen erst oberhalb von
	// 640 px (vorher `>=`, dadurch wurde bei exakt 640 die 170 px breite
	// Zelle geladen und der Balken lief aus dem Bild).
	if (ScreenWidth > 640)
		iRes = 640;
	else
		iRes = 320;

	char sz[256];

	if (!pWeapon)
		return;

	memset(&pWeapon->rcActive, 0, sizeof(Rect));
	memset(&pWeapon->rcInactive, 0, sizeof(Rect));
	memset(&pWeapon->rcAmmo, 0, sizeof(Rect));
	memset(&pWeapon->rcAmmo2, 0, sizeof(Rect));
	pWeapon->hInactive = 0;
	pWeapon->hActive = 0;
	pWeapon->hAmmo = 0;
	pWeapon->hAmmo2 = 0;

	sprintf(sz, "sprites/%s.txt", pWeapon->szName);
	client_sprite_t* pList = SPR_GetList(sz, &i);

	if (!pList)
	{
		if (pWeapon->iAmmoType > 0)
			gEngfuncs.Con_DPrintf("[spr] %s: keine Sprite-Liste (Eintraege fehlen)\n", sz);
		return;
	}

	// Eintragsweiser Rueckfall: fehlt ein 640er-Eintrag (z. B. "weapon" in
	// weapon_shotgun.txt), wird nur dieser Eintrag aus der 320er-Liste
	// geladen. Frueher fiel die ganze Waffe auf 320 zurueck, wodurch die
	// 640er-Zellen (gestapelte Gausspistol-Batterien, groessere Icons) nie
	// verwendet wurden.
	auto GetEntry = [&](const char* pszKey) -> client_sprite_t*
	{
		client_sprite_t* pEntry = GetSpriteList(pList, pszKey, iRes, i);
		if (!pEntry && iRes == 640)
			pEntry = GetSpriteList(pList, pszKey, 320, i);
		return pEntry;
	};

	client_sprite_t* p;

	p = GetEntry("crosshair");
	if (p)
	{
		sprintf(sz, "sprites/%s.spr", p->szSprite);
		pWeapon->hCrosshair = SPR_Load(sz);
		pWeapon->rcCrosshair = p->rc;
	}
	else
		pWeapon->hCrosshair = 0;

	p = GetEntry("autoaim");
	if (p)
	{
		sprintf(sz, "sprites/%s.spr", p->szSprite);
		pWeapon->hAutoaim = SPR_Load(sz);
		pWeapon->rcAutoaim = p->rc;
	}
	else
		pWeapon->hAutoaim = 0;

	p = GetEntry("zoom");
	if (p)
	{
		sprintf(sz, "sprites/%s.spr", p->szSprite);
		pWeapon->hZoomedCrosshair = SPR_Load(sz);
		pWeapon->rcZoomedCrosshair = p->rc;
	}
	else
	{
		pWeapon->hZoomedCrosshair = pWeapon->hCrosshair; //default to non-zoomed crosshair
		pWeapon->rcZoomedCrosshair = pWeapon->rcCrosshair;
	}

	p = GetEntry("zoom_autoaim");
	if (p)
	{
		sprintf(sz, "sprites/%s.spr", p->szSprite);
		pWeapon->hZoomedAutoaim = SPR_Load(sz);
		pWeapon->rcZoomedAutoaim = p->rc;
	}
	else
	{
		pWeapon->hZoomedAutoaim = pWeapon->hZoomedCrosshair; //default to zoomed crosshair
		pWeapon->rcZoomedAutoaim = pWeapon->rcZoomedCrosshair;
	}

	p = GetEntry("weapon");
	if (p)
	{
		sprintf(sz, "sprites/%s.spr", p->szSprite);
		pWeapon->hInactive = SPR_Load(sz);
		pWeapon->rcInactive = p->rc;

		// Reihenfolge beachtet: rcActive wird erst im naechsten Block gesetzt.
		gHR.iHistoryGap = V_max(gHR.iHistoryGap, pWeapon->rcInactive.bottom - pWeapon->rcInactive.top);
	}
	else
		pWeapon->hInactive = 0;

	p = GetEntry("weapon_s");
	if (p)
	{
		sprintf(sz, "sprites/%s.spr", p->szSprite);
		pWeapon->hActive = SPR_Load(sz);
		pWeapon->rcActive = p->rc;
	}
	else
		pWeapon->hActive = 0;

	p = GetEntry("ammo");
	if (p)
	{
		sprintf(sz, "sprites/%s.spr", p->szSprite);
		pWeapon->hAmmo = SPR_Load(sz);
		pWeapon->rcAmmo = p->rc;

		gHR.iHistoryGap = V_max(gHR.iHistoryGap, pWeapon->rcActive.bottom - pWeapon->rcActive.top);
	}
	else
		pWeapon->hAmmo = 0;

	p = GetEntry("ammo2");
	if (p)
	{
		sprintf(sz, "sprites/%s.spr", p->szSprite);
		pWeapon->hAmmo2 = SPR_Load(sz);
		pWeapon->rcAmmo2 = p->rc;

		gHR.iHistoryGap = V_max(gHR.iHistoryGap, pWeapon->rcActive.bottom - pWeapon->rcActive.top);
	}
	else
		pWeapon->hAmmo2 = 0;

	// Diagnose (2026-11-30): Munitionssymbol fehlt bei einigen Waffen im HUD.
	// Loggt nur den Fehlerfall fuer Waffen mit Munitionstyp, sichtbar mit -dev.
	if (0 == pWeapon->hAmmo && pWeapon->iAmmoType > 0)
	{
		gEngfuncs.Con_DPrintf("[spr] %s iRes=%d eintraege=%d ammo=0 rc=%d,%d,%d,%d\n",
			pWeapon->szName, iRes, i, pWeapon->rcAmmo.left, pWeapon->rcAmmo.top,
			pWeapon->rcAmmo.right, pWeapon->rcAmmo.bottom);
	}
}

// Returns the first weapon for a given slot.
WEAPON* WeaponsResource::GetFirstPos(int iSlot)
{
	if (iSlot < 0 || iSlot >= MAX_WEAPON_SLOT_COUNT)
		return NULL;

	WEAPON* pret = NULL;

	for (int i = 0; i < MAX_WEAPON_POSITIONS; i++)
	{
		if (rgSlots[iSlot][i] && HasAmmo(rgSlots[iSlot][i]))
		{
			pret = rgSlots[iSlot][i];
			break;
		}
	}

	return pret;
}


WEAPON* WeaponsResource::GetNextActivePos(int iSlot, int iSlotPos)
{
	if (iSlot < 0 || iSlot >= MAX_WEAPON_SLOT_COUNT || iSlotPos < -1 || iSlotPos >= MAX_WEAPON_POSITIONS - 1)
		return NULL;

	for (int pos = iSlotPos + 1; pos < MAX_WEAPON_POSITIONS; ++pos)
	{
		WEAPON* p = rgSlots[iSlot][pos];
		if (p && HasAmmo(p))
			return p;
	}

	return NULL;
}


int giBucketHeight, giBucketWidth, giABHeight, giABWidth; // Ammo Bar width and height

HSPRITE ghsprBuckets; // Sprite for top row of weapons menu

DECLARE_MESSAGE(m_Ammo, CurWeapon);	 // Current weapon and clip
DECLARE_MESSAGE(m_Ammo, WeaponList); // new weapon type
DECLARE_MESSAGE(m_Ammo, AmmoX);		 // update known ammo type's count
DECLARE_MESSAGE(m_Ammo, AmmoPickup); // flashes an ammo pickup record
DECLARE_MESSAGE(m_Ammo, WeapPickup); // flashes a weapon pickup record
DECLARE_MESSAGE(m_Ammo, HideWeapon); // hides the weapon, ammo, and crosshair displays temporarily
DECLARE_MESSAGE(m_Ammo, ItemPickup);

DECLARE_COMMAND(m_Ammo, Slot1);
DECLARE_COMMAND(m_Ammo, Slot2);
DECLARE_COMMAND(m_Ammo, Slot3);
DECLARE_COMMAND(m_Ammo, Slot4);
DECLARE_COMMAND(m_Ammo, Slot5);
DECLARE_COMMAND(m_Ammo, Slot6);
DECLARE_COMMAND(m_Ammo, Slot7);
DECLARE_COMMAND(m_Ammo, Slot8);
DECLARE_COMMAND(m_Ammo, Slot9);
DECLARE_COMMAND(m_Ammo, Slot10);
DECLARE_COMMAND(m_Ammo, LastWeapon);
DECLARE_COMMAND(m_Ammo, Close);
DECLARE_COMMAND(m_Ammo, NextWeapon);
DECLARE_COMMAND(m_Ammo, PrevWeapon);

// width of ammo fonts
#define AMMO_SMALL_WIDTH 10
#define AMMO_LARGE_WIDTH 20

#define HISTORY_DRAW_TIME "5"

// Retail (client.dll FUN_100244a0 / FUN_100248d0): invnext und invprev tauschen
// die Durchlaufrichtung, sobald hud_reverseweapons != 0 ist.
static cvar_t* g_pCvarReverseWeapons = NULL;

// Retail (client.dll FUN_10024730): bei hud_autoswitch != 0 schaltet der
// Slot-Durchlauf sofort auf die markierte Waffe um, sonst nur markieren.
static cvar_t* g_pCvarAutoSwitch = NULL;

static bool AutoSwitchEnabled()
{
	return g_pCvarAutoSwitch && g_pCvarAutoSwitch->value != 0.0f;
}

// Retail CHudAmmo::UserCmd_LastWeapon (client.dll 0x10022700) springt auf den
// gemeinsamen Slot-Selektor (0x100237e0 -> 0x10036c70); SDK hatte kein
// lastinv-Kommando. Buchhaltung der zuletzt aktiven Waffe fuer diese Auswahl.
static int g_iLastWeaponId = 0;
static int g_iActiveWeaponId = 0;

bool CHudAmmo::Init()
{
	gHUD.AddHudElem(this);

	HOOK_MESSAGE(CurWeapon);
	HOOK_MESSAGE(WeaponList);
	HOOK_MESSAGE(AmmoPickup);
	HOOK_MESSAGE(WeapPickup);
	HOOK_MESSAGE(ItemPickup);
	HOOK_MESSAGE(HideWeapon);
	HOOK_MESSAGE(AmmoX);

	HOOK_COMMAND("slot1", Slot1);
	HOOK_COMMAND("slot2", Slot2);
	HOOK_COMMAND("slot3", Slot3);
	HOOK_COMMAND("slot4", Slot4);
	HOOK_COMMAND("slot5", Slot5);
	HOOK_COMMAND("slot6", Slot6);
	HOOK_COMMAND("slot7", Slot7);
	HOOK_COMMAND("slot8", Slot8);
	HOOK_COMMAND("slot9", Slot9);
	HOOK_COMMAND("slot10", Slot10);
	HOOK_COMMAND("cancelselect", Close);
	HOOK_COMMAND("invnext", NextWeapon);
	HOOK_COMMAND("invprev", PrevWeapon);
	HOOK_COMMAND("lastinv", LastWeapon);

	Reset();

	CVAR_CREATE("hud_drawhistory_time", HISTORY_DRAW_TIME, 0);
	CVAR_CREATE("hud_fastswitch", "0", FCVAR_ARCHIVE); // controls whether or not weapons can be selected in one keypress
	// Retail CHudAmmo::Init (FUN_10022730) registriert hud_autoswitch "1" mit
	// FCVAR_ARCHIVE; FUN_10024730 schaltet damit beim Durchlaufen eines Slots
	// sofort auf die naechste Waffe um (0 = nur markieren).
	g_pCvarAutoSwitch = CVAR_CREATE("hud_autoswitch", "1", FCVAR_ARCHIVE);
	// Retail CHudAmmo::Init (FUN_10022730) registriert hud_reverseweapons; die
	// invnext/invprev-Handler (client.dll FUN_100244a0 / FUN_100248d0) tauschen
	// bei != 0 die Richtung.
	g_pCvarReverseWeapons = CVAR_CREATE("hud_reverseweapons", "0", FCVAR_ARCHIVE);

	m_iFlags |= HUD_ACTIVE; //!!!

	gWR.Init();
	gHR.Init();

	return true;
}

void CHudAmmo::Reset()
{
	m_fFade = 0;
	m_iFlags |= HUD_ACTIVE; //!!!

	gpActiveSel = NULL;
	gHUD.m_iHideHUDDisplay = 0;

	gWR.Reset();
	gHR.Reset();
}

bool CHudAmmo::VidInit()
{
	// Load sprites for buckets (top row of weapon menu)
	m_HUD_bucket0 = gHUD.GetSpriteIndex("bucket1");
	m_HUD_selection = gHUD.GetSpriteIndex("selection");
	m_HUD_glowBracketLeft = gHUD.GetSpriteIndex("glow_bracketleft");
	m_HUD_glowBracketRight = gHUD.GetSpriteIndex("glow_bracketright");
	{
		// Retail FUN_10024ef0: Waffenliste zeigt alle 9 Slots mit den
		// glow_*-HUD-Sprites (640: 256x64) statt der kleinen weapon_*-Zellen.
		static const char* const s_rgGlowNames[9] = {
			"glow_knife", "glow_pistol", "glow_shotgun", "glow_minigun",
			"glow_beamgun", "glow_dml", "glow_grenade", "glow_chemgun",
			"glow_aicore"
		};
		static const char* const s_rgGlowNoNames[9] = {
			"glow_knife_no", "glow_pistol_no", "glow_shotgun_no", "glow_minigun_no",
			"glow_beamgun_no", "glow_dml_no", "glow_grenade_no", "glow_chemgun_no",
			"glow_aicore_no"
		};
		for (int i = 0; i < 9; ++i)
		{
			m_HUD_glowWeapon[i] = gHUD.GetSpriteIndex(s_rgGlowNames[i]);
			m_HUD_glowWeaponNo[i] = s_rgGlowNoNames[i]
				? gHUD.GetSpriteIndex(s_rgGlowNoNames[i]) : m_HUD_glowWeapon[i];
			if (m_HUD_glowWeaponNo[i] < 0)
				m_HUD_glowWeaponNo[i] = m_HUD_glowWeapon[i];
		}
	}

	ghsprBuckets = gHUD.GetSprite(m_HUD_bucket0);
	giBucketWidth = gHUD.GetSpriteRect(m_HUD_bucket0).right - gHUD.GetSpriteRect(m_HUD_bucket0).left;
	giBucketHeight = gHUD.GetSpriteRect(m_HUD_bucket0).bottom - gHUD.GetSpriteRect(m_HUD_bucket0).top;

	gHR.iHistoryGap = V_max(gHR.iHistoryGap, gHUD.GetSpriteRect(m_HUD_bucket0).bottom - gHUD.GetSpriteRect(m_HUD_bucket0).top);

	// If we've already loaded weapons, let's get new sprites
	gWR.LoadAllWeaponSprites();

	int nScale = 1;

	if (ScreenWidth >= 640)
		nScale = 2;

	giABWidth = 10 * nScale;
	giABHeight = 2 * nScale;

	return true;
}

//
// Think:
//  Used for selection of weapon menu item.
//
void CHudAmmo::Think()
{
	if (gHUD.m_fPlayerDead)
		return;

	// Statuszeile fuer die Analyse: welche Waffe ist aktiv, mit welchem Magazin,
	// Reservemunition, Flags und Auswahlzustand. Abschaltbar mit `gm_info 0`.
	{
		static float s_flNextInfo = 0.0f;
		const float flNow = gEngfuncs.GetClientTime();

		if (flNow >= s_flNextInfo)
		{
			s_flNextInfo = flNow + 2.0f;

			static bool s_bInfoCvar = false;
			if (!s_bInfoCvar)
			{
				gEngfuncs.pfnRegisterVariable("gm_info", "1", FCVAR_ARCHIVE);
				s_bInfoCvar = true;
			}

			if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f && m_pWeapon)
			{
				gEngfuncs.Con_Printf("[info] waffe=%s id=%d mag=%d max1=%d max2=%d "
					"flags=0x%x slot=%d out=%d\n",
					m_pWeapon->szName, m_pWeapon->iId, m_pWeapon->iClip,
					m_pWeapon->iMax1, m_pWeapon->iMax2, m_pWeapon->iFlags,
					m_pWeapon->iSlot, gWR.iOldWeaponBits);
			}
		}
	}

	if (gHUD.m_iWeaponBits != gWR.iOldWeaponBits)
	{
		gWR.iOldWeaponBits = gHUD.m_iWeaponBits;

		for (int i = MAX_WEAPONS - 1; i > 0; i--)
		{
			WEAPON* p = gWR.GetWeapon(i);

			if (p && WEAPON_NONE != p->iId)
			{
				if (gHUD.HasWeapon(p->iId))
					gWR.PickupWeapon(p);
				else
					gWR.DropWeapon(p);
			}
		}
	}

	if (!gpActiveSel)
		return;

	// has the player selected one?
	if ((gHUD.m_iKeyBits & IN_ATTACK) != 0)
	{
		if (gpActiveSel != (WEAPON*)1)
		{
			char szCmd[64];
			const char* pszCmd = CustomCommandForEntry(gpActiveSel, szCmd, sizeof(szCmd));

			// Retail FUN_100239e0 schickt zuerst den Klassennamen des
			// gewaehlten Slot-9-Eintrags (z. B. "cust_2ShotgunShells") und
			// danach das feste Folgekommando.
			ServerCmd(gpActiveSel->szName);
			if (pszCmd && pszCmd[0] != '\0')
				ServerCmd(pszCmd);

			g_weaponselect = gpActiveSel->iId;
			if (gEngfuncs.pfnGetCvarFloat("gm_test_custom") > 0.0f)
				gEngfuncs.Con_Printf("[test] custom select: entry=%s cmd=%s slider=%d\n",
					gpActiveSel->szName, pszCmd && pszCmd[0] ? pszCmd : "(keins)",
					(gpActiveSel->iId >= 0 && gpActiveSel->iId < 48) ? g_rgSliderValues[gpActiveSel->iId] : -1);
		}

		gpLastSel = gpActiveSel;
		gpActiveSel = NULL;
		gHUD.m_iKeyBits &= ~IN_ATTACK;

		PlaySound("common/wpn_select.wav", 1);
	}
}

// Folgekommando beim Bestaetigen eines Slot-9-Eintrags.
//
// Belegter Retail-Pfad (client.dll, SHA-256 4d291849...):
// - FUN_10025850 (aufgerufen beim Umschalten auf einen Slot-9-Eintrag und von
//   FUN_10024330) kopiert den Klassennamen in einen 32-Byte-Puffer, sucht '_'
//   und schreibt sprintf("%d", wert) ab Position '_' + 2. Aus
//   "cust_2ShotgunShells" und Wert 2 wird also "cust_22".
//   Der Wert stammt aus dem Eintragsfeld +0x130, das der SliderX-Handler
//   FUN_10023780 aus der Servernachricht fuellt.
// - FUN_100239e0 schickt zusaetzlich ein festes Kommando:
//   "cust_2MinigunCooled" -> "cust_20", "cust_2GaussPistolSniper" -> nichts,
//   alle anderen -> "cust_14" (Option 1, Wert 4), DAT_100872cc = 4.
//
// Der Port folgt zuerst dem Wert-Pfad; nur wenn fuer den Eintrag noch kein
// SliderX-Wert vorliegt (0), greift das feste Retail-Kommando. Ein Zyklus
// 1..4 gibt es weder hier noch im Retail.
static const char* CustomCommandForEntry(const WEAPON* pWeapon, char* pszOut, int iOutSize)
{
	pszOut[0] = '\0';

	if (!pWeapon || pWeapon->szName[0] == '\0')
		return pszOut;

	const int iSlider = (pWeapon->iId >= 0 && pWeapon->iId < 48) ? g_rgSliderValues[pWeapon->iId] : 0;

	if (iSlider >= 1 && iSlider <= 4)
	{
		char szBuf[32];
		strncpy(szBuf, pWeapon->szName, sizeof(szBuf) - 1);
		szBuf[sizeof(szBuf) - 1] = '\0';

		char* pUnderscore = strchr(szBuf, '_');
		if (pUnderscore && pUnderscore - szBuf == 4)
		{
			// Retail schreibt die Zahl ueber den Rest des Klassennamens.
			snprintf(pUnderscore + 2, sizeof(szBuf) - (size_t)(pUnderscore + 2 - szBuf), "%d", iSlider);
			snprintf(pszOut, iOutSize, "%s", szBuf);
			return pszOut;
		}
	}

	if (strcmp(pWeapon->szName, "cust_2GaussPistolSniper") == 0)
		return pszOut;

	if (strcmp(pWeapon->szName, "cust_2MinigunCooled") == 0)
		snprintf(pszOut, iOutSize, "cust_20");
	else
		snprintf(pszOut, iOutSize, "cust_14");

	return pszOut;
}

//
// Moduswechsel bei offenem Custom-Menue: die Tasten "naechste/vorherige
// Waffe" waehlen den Modus (Retail-Hinweistext im Referenzbild: "PRESS YOUR
// NEXT OR PREVIOUS WEAPON KEYS TO SELECT RAPID FIRE MODE"). Der Client zaehlt
// den Wert des aktiven Eintrags 1..4 weiter und schickt "cust_<Option><Wert>";
// der Server antwortet mit SliderX, sodass die Anzeige den neuen Stand zeigt.
static bool CycleCustomValue(int iDirection)
{
	if (!gpActiveSel || gpActiveSel == (WEAPON*)1)
		return false;

	if (strncmp(gpActiveSel->szName, "cust_", 5) != 0)
		return false;

	const int iId = gpActiveSel->iId;

	if (iId < 0 || iId >= 48)
		return false;

	int iValue = g_rgSliderValues[iId] + iDirection;

	if (iValue < 1)
		iValue = 4;
	if (iValue > 4)
		iValue = 1;

	g_rgSliderValues[iId] = iValue;

	char szCmd[64];
	snprintf(szCmd, sizeof(szCmd), "cust_%c%d", gpActiveSel->szName[5], iValue);
	ServerCmd(szCmd);

	if (gEngfuncs.pfnGetCvarFloat("gm_test_custom") > 0.0f)
		gEngfuncs.Con_Printf("[test] custom cycle: %s -> %s\n", gpActiveSel->szName, szCmd);

	return true;
}

// Testtreiber fuer gezielte A/B-Messungen: sendet `cust_<Ziffer><Wert>` fuer
// den Slot-9-Eintrag mit der angegebenen Item-ID. Die Ziffer stammt wie im
// Menue aus dem Klassennamen (cust_1BeamFrequency -> '1').
bool CHud::TestSetCustomOption(int iId, int iValue)
{
	if (iValue < 1)
		iValue = 1;
	if (iValue > 4)
		iValue = 4;

	// Nur senden, wenn die aktive Waffe zu dem Eintrag passt: der Server wendet
	// `cust_*` immer auf die gerade gehaltene Waffe an (client.cpp).
	const char* pszWeapon = (g_iActiveWeaponId >= 0 && g_iActiveWeaponId < MAX_WEAPONS)
		? gWR.GetWeapon(g_iActiveWeaponId)->szName : nullptr;
	const char* pszKeyword = CustomKeywordForWeapon(pszWeapon);
	if (!pszKeyword)
	{
		static int s_iNullKeyLogs = 0;
		if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f && s_iNullKeyLogs++ < 3)
			gEngfuncs.Con_Printf("[test] cust kein keyword: waffe=%s id=%d\n",
				pszWeapon ? pszWeapon : "(leer)", g_iActiveWeaponId);
		return false;
	}

	bool bFoundId = false;
	for (int iPos = 0; iPos < MAX_WEAPON_POSITIONS; ++iPos)
	{
		WEAPON* p = gWR.GetWeaponSlot(9, iPos);
		if (!p)
			continue;
		if (p->iId == iId)
			bFoundId = true;
		if (p->iId != iId)
			continue;
		if (strncmp(p->szName, "cust_", 5) != 0)
			continue;
		if (!CustomNameMatches(p->szName, pszKeyword))
			continue;

		char szCmd[64];
		snprintf(szCmd, sizeof(szCmd), "cust_%c%d\n", p->szName[5], iValue);
		gEngfuncs.pfnClientCmd(szCmd);

		if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f)
			gEngfuncs.Con_Printf("[test] cust set: %s -> %s\n", p->szName, szCmd);

		g_rgSliderValues[iId] = iValue;
		return true;
	}

	{
		static int s_iMissLogs = 0;
		if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f && s_iMissLogs++ < 2)
			gEngfuncs.Con_Printf("[test] cust miss: id=%d waffe=%s kw=%s slot9_id=%d\n",
				iId, pszWeapon ? pszWeapon : "(leer)", pszKeyword, bFoundId ? 1 : 0);
	}

	return false;
}

// Helper function to return a Ammo pointer from id
//

HSPRITE* WeaponsResource::GetAmmoPicFromWeapon(int iAmmoId, Rect& rect)
{
	for (int i = 0; i < MAX_WEAPONS; i++)
	{
		if (rgWeapons[i].iAmmoType == iAmmoId)
		{
			rect = rgWeapons[i].rcAmmo;
			return &rgWeapons[i].hAmmo;
		}
		else if (rgWeapons[i].iAmmo2Type == iAmmoId)
		{
			rect = rgWeapons[i].rcAmmo2;
			return &rgWeapons[i].hAmmo2;
		}
	}

	return NULL;
}


// Menu Selection Code

void WeaponsResource::SelectSlot(int iSlot, bool fAdvance, int iDirection)
{
	if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f)
		gEngfuncs.Con_Printf("[test] SelectSlot slot=%d advance=%d dir=%d\n", iSlot, fAdvance ? 1 : 0, iDirection);
	if (gHUD.m_Menu.m_fMenuDisplayed && (!fAdvance) && (iDirection == 1))
	{										   // menu is overriding slot use commands
		gHUD.m_Menu.SelectMenuItem(iSlot + 1); // slots are one off the key numbers
		return;
	}

	if (iSlot < 0 || iSlot >= MAX_WEAPON_SLOT_COUNT)
		return;

	if (gHUD.m_fPlayerDead || (gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL)) != 0)
		return;

	// Retail WeaponsResource::SelectSlot (client.dll 0x10023559 ff.) prueft nur
	// m_fPlayerDead und m_iHideHUDDisplay & (HIDEHUD_WEAPONS|HIDEHUD_ALL) -
	// keinen Suit. Gunman kennt item_suit gar nicht (0 von 86 Maps), ein
	// HasSuit()-Gate wuerde die Waffenliste dauerhaft abschalten.
	if (!gHUD.HasAnyWeapons())
		return;

	WEAPON* p = NULL;
	bool fastSwitch = CVAR_GET_FLOAT("hud_fastswitch") != 0;

	if ((gpActiveSel == NULL) || (gpActiveSel == (WEAPON*)1) || (iSlot != gpActiveSel->iSlot))
	{
		PlaySound("common/wpn_hudon.wav", 1);
		p = GetFirstPos(iSlot);

		if (p && fastSwitch) // check for fast weapon switch mode
		{
			// if fast weapon switch is on, then weapons can be selected in a single keypress
			// but only if there is only one item in the bucket
			WEAPON* p2 = GetNextActivePos(p->iSlot, p->iSlotPos);
			if (!p2)
			{ // only one active item in bucket, so change directly to weapon
				ServerCmd(p->szName);
				g_weaponselect = p->iId;
				return;
			}
		}
	}
	else
	{
		PlaySound("common/wpn_moveselect.wav", 1);
		if (gpActiveSel)
			p = GetNextActivePos(gpActiveSel->iSlot, gpActiveSel->iSlotPos);
		if (!p)
			p = GetFirstPos(iSlot);

		// Retail FUN_10024730: im Slot-Durchlauf schaltet hud_autoswitch die
		// markierte Waffe sofort um; bei 0 bleibt es bei der Markierung.
		if (p && AutoSwitchEnabled())
		{
			ServerCmd(p->szName);
			g_weaponselect = p->iId;
		}
	}


	if (!p) // no selection found
	{
		// just display the weapon list, unless fastswitch is on just ignore it
		if (!fastSwitch)
			gpActiveSel = (WEAPON*)1;
		else
			gpActiveSel = NULL;
	}
	else
		gpActiveSel = p;

}

//------------------------------------------------------------------------
// Message Handlers
//------------------------------------------------------------------------

//
// AmmoX  -- Update the count of a known type of ammo
//
bool CHudAmmo::MsgFunc_AmmoX(const char* pszName, int iSize, void* pbuf)
{
	BEGIN_READ(pbuf, iSize);

	int iIndex = READ_BYTE();
	int iCount = READ_BYTE();

	gWR.SetAmmo(iIndex, abs(iCount));

	return true;
}

bool CHudAmmo::MsgFunc_AmmoPickup(const char* pszName, int iSize, void* pbuf)
{
	BEGIN_READ(pbuf, iSize);
	int iIndex = READ_BYTE();
	int iCount = READ_BYTE();

	// Add ammo to the history
	gHR.AddToHistory(HISTSLOT_AMMO, iIndex, abs(iCount));

	return true;
}

bool CHudAmmo::MsgFunc_WeapPickup(const char* pszName, int iSize, void* pbuf)
{
	BEGIN_READ(pbuf, iSize);
	int iIndex = READ_BYTE();

	// Add the weapon to the history
	gHR.AddToHistory(HISTSLOT_WEAP, iIndex);

	return true;
}

bool CHudAmmo::MsgFunc_ItemPickup(const char* pszName, int iSize, void* pbuf)
{
	BEGIN_READ(pbuf, iSize);
	const char* szName = READ_STRING();

	// Add the weapon to the history
	gHR.AddToHistory(HISTSLOT_ITEM, szName);

	return true;
}


bool CHudAmmo::MsgFunc_HideWeapon(const char* pszName, int iSize, void* pbuf)
{
	BEGIN_READ(pbuf, iSize);

	gHUD.m_iHideHUDDisplay = READ_BYTE();

	if (0 != gEngfuncs.IsSpectateOnly())
		return true;

	if ((gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL)) != 0)
	{
		static Rect nullrc;
		gpActiveSel = NULL;
		SetCrosshair(0, nullrc, 0, 0, 0);
	}
	else
	{
		if (m_pWeapon)
			SetCrosshair(m_pWeapon->hCrosshair, m_pWeapon->rcCrosshair, 255, 255, 255);
	}

	return true;
}

//
//  CurWeapon: Update hud state with the current weapon and clip count. Ammo
//  counts are updated with AmmoX. Server assures that the Weapon ammo type
//  numbers match a real ammo type.
//
bool CHudAmmo::MsgFunc_CurWeapon(const char* pszName, int iSize, void* pbuf)
{
	static Rect nullrc;
	bool fOnTarget = false;

	BEGIN_READ(pbuf, iSize);

	int iState = READ_BYTE();
	int iId = READ_CHAR();
	int iClip = READ_CHAR();

	// Rohwerte des Servers protokollieren: das ist der autoritative Stand
	// (Waffe, Magazin, Ziel-Status), bevor die HUD-Logik ihn interpretiert.
	if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f)
	{
		gEngfuncs.Con_Printf("[info] CurWeapon state=%d id=%d clip=%d\n",
			iState, iId, iClip);
	}

	// detect if we're also on target
	if (iState > 1)
	{
		fOnTarget = true;
	}

	if (iId < 1)
	{
		SetCrosshair(0, nullrc, 0, 0, 0);
		m_pWeapon = nullptr;
		return false;
	}

	if (g_iUser1 != OBS_IN_EYE)
	{
		// Is player dead???
		if ((iId == -1) && (iClip == -1))
		{
			gHUD.m_fPlayerDead = true;
			gpActiveSel = NULL;
			return true;
		}
		gHUD.m_fPlayerDead = false;
	}

	WEAPON* pWeapon = gWR.GetWeapon(iId);

	if (!pWeapon)
		return false;

	if (iClip < -1)
		pWeapon->iClip = abs(iClip);
	else
		pWeapon->iClip = iClip;


	if (iState == 0) // we're not the current weapon, so update no more
		return true;

	// lastinv-Buchhaltung (Retail CHudAmmo::UserCmd_LastWeapon, 0x10022700):
	// die zuletzt aktive Waffe merken, bevor die neue gesetzt wird.
	if (pWeapon->iId != g_iActiveWeaponId)
	{
		if (g_iActiveWeaponId > 0)
			g_iLastWeaponId = g_iActiveWeaponId;
		g_iActiveWeaponId = pWeapon->iId;
	}

	m_pWeapon = pWeapon;

	if (gHUD.m_iFOV >= 90)
	{ // normal crosshairs
		if (fOnTarget && 0 != m_pWeapon->hAutoaim)
			SetCrosshair(m_pWeapon->hAutoaim, m_pWeapon->rcAutoaim, 255, 255, 255);
		else
			SetCrosshair(m_pWeapon->hCrosshair, m_pWeapon->rcCrosshair, 255, 255, 255);
	}
	else
	{ // zoomed crosshairs
		if (fOnTarget && 0 != m_pWeapon->hZoomedAutoaim)
			SetCrosshair(m_pWeapon->hZoomedAutoaim, m_pWeapon->rcZoomedAutoaim, 255, 255, 255);
		else
			SetCrosshair(m_pWeapon->hZoomedCrosshair, m_pWeapon->rcZoomedCrosshair, 255, 255, 255);
	}

	m_fFade = 200.0f; //!!!
	m_iFlags |= HUD_ACTIVE;

	return true;
}

//
// WeaponList -- Tells the hud about a new weapon type.
//
bool CHudAmmo::MsgFunc_WeaponList(const char* pszName, int iSize, void* pbuf)
{
	BEGIN_READ(pbuf, iSize);

	WEAPON Weapon;

	strncpy(Weapon.szName, READ_STRING(), MAX_WEAPON_NAME);
	Weapon.szName[sizeof(Weapon.szName) - 1] = '\0';
	Weapon.iAmmoType = (int)READ_CHAR();

	Weapon.iMax1 = READ_BYTE();
	if (Weapon.iMax1 == 255)
		Weapon.iMax1 = -1;

	Weapon.iAmmo2Type = READ_CHAR();
	Weapon.iMax2 = READ_BYTE();
	if (Weapon.iMax2 == 255)
		Weapon.iMax2 = -1;

	Weapon.iSlot = READ_CHAR();
	Weapon.iSlotPos = READ_CHAR();
	Weapon.iId = READ_CHAR();
	Weapon.iFlags = READ_BYTE();
	Weapon.iClip = 0;

	if (Weapon.iId < 0 || Weapon.iId >= MAX_WEAPONS)
		return 0;

	if (Weapon.iSlot < 0 || Weapon.iSlot >= MAX_WEAPON_SLOT_COUNT)
		return 0;

	if (Weapon.iSlotPos < -1 || Weapon.iSlotPos >= MAX_WEAPON_POSITIONS)
		return 0;

	if (Weapon.iAmmoType < -1 || Weapon.iAmmoType >= MAX_AMMO_TYPES)
		return 0;

	if (Weapon.iAmmo2Type < -1 || Weapon.iAmmo2Type >= MAX_AMMO_TYPES)
		return 0;

	if (Weapon.iAmmoType >= 0 && Weapon.iMax1 == 0)
		return 0;

	if (Weapon.iAmmo2Type >= 0 && Weapon.iMax2 == 0)
		return 0;

	gWR.AddWeapon(&Weapon);

	return true;
}

//------------------------------------------------------------------------
// Command Handlers
//------------------------------------------------------------------------
// Slot button pressed
void CHudAmmo::SlotInput(int iSlot)
{
	if (gViewPort && gViewPort->SlotInput(iSlot))
		return;

	gWR.SelectSlot(iSlot, false, 1);
}

// Kennwort der aktiven Waffe fuer den Vergleich mit den cust_*-Eintraegen.
static const char* CustomKeywordForWeapon(const char* pszWeapon)
{
	struct Map { const char* pszWeapon; const char* pszKey; };
	static const Map s_Map[] = {
		{ "weapon_shotgun", "shotgun" },
		{ "weapon_minigun", "minigun" },
		{ "weapon_mechagun", "minigun" },
		{ "weapon_beamgun", "beam" },
		{ "weapon_polarisblade", "beam" },
		{ "weapon_gausspistol", "gauss" },
		{ "weapon_pistol", "gauss" },
		{ "weapon_dml", "dml" },
		{ "weapon_mule", "dml" },
		{ "weapon_dmlGrenade", "dml" },
		{ "weapon_dmlgrenade", "dml" },
		{ "weapon_SPchemicalgun", "chem" },
		{ "weapon_chemgun", "chem" },
		{ "weapon_fists", "fists" },
		{ "weapon_crowbar", "crowbar" },
		{ "weapon_aicore", "aicore" },
	};
	for (const Map& entry : s_Map)
	{
		if (strcmp(pszWeapon, entry.pszWeapon) == 0)
			return entry.pszKey;
	}
	return nullptr;
}

static bool CustomNameMatches(const char* pszCustomName, const char* pszKeyword)
{
	if (!pszCustomName || !pszKeyword || pszCustomName[0] == '\0')
		return false;

	const size_t iLen = strlen(pszKeyword);
	const char* p = pszCustomName;
	while (*p)
	{
		if (tolower((unsigned char)*p) == tolower((unsigned char)*pszKeyword)
			&& strnicmp(p, pszKeyword, iLen) == 0)
			return true;
		++p;
	}
	return false;
}

void CHudAmmo::OpenCustomSelection()
{
	if (!m_pWeapon || gHUD.m_fPlayerDead)
		return;

	const char* pszKeyword = CustomKeywordForWeapon(m_pWeapon->szName);
	if (!pszKeyword)
		return;

	// Bereits offen: zum naechsten passenden Modus weiterschalten.
	WEAPON* pStart = nullptr;
	int iStartPos = -1;
	if (gpActiveSel && gpActiveSel != (WEAPON*)1)
	{
		pStart = gpActiveSel;
		iStartPos = pStart->iSlotPos;
	}

	WEAPON* pFirst = nullptr;
	WEAPON* pNext = nullptr;
	for (int iPos = 0; iPos < MAX_WEAPON_POSITIONS; ++iPos)
	{
		WEAPON* p = gWR.GetWeaponSlot(9, iPos);
		if (!p || p->iId == 0)
			continue;
		if (!CustomNameMatches(p->szName, pszKeyword))
			continue;
		if (!pFirst)
			pFirst = p;
		if (pStart && iPos > iStartPos)
		{
			pNext = p;
			break;
		}
	}

	WEAPON* pTarget = pNext ? pNext : pFirst;
	if (gEngfuncs.pfnGetCvarFloat("gm_test_custom") > 0.0f)
	{
		gEngfuncs.Con_Printf("[test] custom open: waffe=%s keyword=%s treffer=%d\n",
			m_pWeapon->szName, pszKeyword, pFirst ? 1 : 0);
		for (int iPos = 0; iPos < MAX_WEAPON_POSITIONS; ++iPos)
		{
			WEAPON* p = gWR.GetWeaponSlot(9, iPos);
			if (p && p->iId != 0)
				gEngfuncs.Con_Printf("[test]   slot9 pos=%d name=%s id=%d\n", iPos, p->szName, p->iId);
		}
	}
	if (!pTarget)
		return;

	gpActiveSel = pTarget;
	PlaySound("common/wpn_hudon.wav", 1);
}

void CHudAmmo::CloseCustomSelection()
{
	// -custom schliesst die Auswahl wieder (Linksklick bleibt bestaetigend).
	if (gpActiveSel && gpActiveSel != (WEAPON*)1)
	{
		gpLastSel = gpActiveSel;
		gpActiveSel = NULL;
		PlaySound("common/wpn_hudoff.wav", 1);
	}
}

void CHudAmmo::UserCmd_Slot1()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(1);
}

void CHudAmmo::UserCmd_Slot2()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(2);
}

void CHudAmmo::UserCmd_Slot3()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(3);
}

void CHudAmmo::UserCmd_Slot4()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(4);
}

void CHudAmmo::UserCmd_Slot5()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(5);
}

void CHudAmmo::UserCmd_Slot6()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(6);
}

void CHudAmmo::UserCmd_Slot7()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(7);
}

void CHudAmmo::UserCmd_Slot8()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(8);
}

void CHudAmmo::UserCmd_Slot9()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(9);
}

void CHudAmmo::UserCmd_Slot10()
{
	// Retail-ItemInfo iSlot ist 1-basiert; Taste N waehlt Bucket N.
	SlotInput(10);
}

void CHudAmmo::UserCmd_Close()
{
	if (gpActiveSel)
	{
		gpLastSel = gpActiveSel;
		gpActiveSel = NULL;
		PlaySound("common/wpn_hudoff.wav", 1);
	}
	else
		EngineClientCmd("escape");
}


// Selects the next item in the weapon menu
void CHudAmmo::UserCmd_NextWeapon()
{
	// Offenes Custom-Menue: diese Taste waehlt den Modus, nicht die Waffe.
	if (CycleCustomValue(1))
		return;

	if (g_pCvarReverseWeapons && g_pCvarReverseWeapons->value != 0.0f)
	{
		UserCmd_PrevWeapon();
		return;
	}

	if (gHUD.m_fPlayerDead || (gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL)) != 0)
		return;

	if (!gpActiveSel || gpActiveSel == (WEAPON*)1)
		gpActiveSel = m_pWeapon;

	int pos = 0;
	int slot = 0;
	if (gpActiveSel)
	{
		pos = gpActiveSel->iSlotPos + 1;
		slot = gpActiveSel->iSlot;
	}

	for (int loop = 0; loop <= 1; loop++)
	{
		for (; slot < MAX_WEAPON_SLOT_COUNT; slot++)
		{
			for (; pos < MAX_WEAPON_POSITIONS; pos++)
			{
				WEAPON* wsp = gWR.GetWeaponSlot(slot, pos);

				if (wsp && gWR.HasAmmo(wsp))
				{
					gpActiveSel = wsp;

					// Retail FUN_10024730 (invnext/invprev): bei
					// hud_autoswitch != 0 sofort umschalten.
					if (AutoSwitchEnabled())
					{
						ServerCmd(wsp->szName);
						g_weaponselect = wsp->iId;
					}
					return;
				}
			}

			pos = 0;
		}

		slot = 0; // start looking from the first slot again
	}

	gpActiveSel = NULL;
}

// Selects the previous item in the menu
void CHudAmmo::UserCmd_PrevWeapon()
{
	// Offenes Custom-Menue: diese Taste waehlt den Modus, nicht die Waffe.
	if (CycleCustomValue(-1))
		return;

	if (g_pCvarReverseWeapons && g_pCvarReverseWeapons->value != 0.0f)
	{
		UserCmd_NextWeapon();
		return;
	}

	if (gHUD.m_fPlayerDead || (gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL)) != 0)
		return;

	if (!gpActiveSel || gpActiveSel == (WEAPON*)1)
		gpActiveSel = m_pWeapon;

	int pos = MAX_WEAPON_POSITIONS - 1;
	int slot = MAX_WEAPON_SLOT_COUNT - 1;
	if (gpActiveSel)
	{
		pos = gpActiveSel->iSlotPos - 1;
		slot = gpActiveSel->iSlot;
	}

	for (int loop = 0; loop <= 1; loop++)
	{
		for (; slot >= 0; slot--)
		{
			for (; pos >= 0; pos--)
			{
				WEAPON* wsp = gWR.GetWeaponSlot(slot, pos);

				if (wsp && gWR.HasAmmo(wsp))
				{
					gpActiveSel = wsp;

					// Retail FUN_10024730 (invnext/invprev): bei
					// hud_autoswitch != 0 sofort umschalten.
					if (AutoSwitchEnabled())
					{
						ServerCmd(wsp->szName);
						g_weaponselect = wsp->iId;
					}
					return;
				}
			}

			pos = MAX_WEAPON_POSITIONS - 1;
		}

			slot = MAX_WEAPON_SLOT_COUNT - 1;
	}

	gpActiveSel = NULL;
}

// Waehlt die zuletzt aktive Waffe erneut (Retail "lastinv").
void CHudAmmo::UserCmd_LastWeapon()
{
	if (gHUD.m_fPlayerDead || (gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL)) != 0)
		return;

	if (g_iLastWeaponId <= 0 || g_iLastWeaponId == g_iActiveWeaponId)
		return;

	WEAPON* wsp = gWR.GetWeapon(g_iLastWeaponId);

	if (!wsp || !wsp->iId || !gWR.HasAmmo(wsp))
		return;

	gpActiveSel = wsp;
	ServerCmd(wsp->szName);
	g_weaponselect = wsp->iId;

	// Nach dem Wechsel zeigt CurWeapon die neue aktive Waffe an; der bisherige
	// Wert wird wieder die "letzte" Waffe (Tausch wie bei Retail).
	int iPrev = g_iActiveWeaponId;
	g_iActiveWeaponId = wsp->iId;
	g_iLastWeaponId = iPrev;
}



//-------------------------------------------------------------------------
// Drawing code
//-------------------------------------------------------------------------

bool CHudAmmo::Draw(float flTime)
{
	int a, x, y, r, g, b;
	int AmmoWidth;

	if ((gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL)) != 0)
		return true;

	// Das Zielvisier wird NICHT zusaetzlich am Modell gezeichnet: Retail
	// tauscht nur das Fadenkreuz-Sprite (MsgFunc_CurWeapon -> SetCrosshair mit
	// hAutoaim bei state > 1). Die frueher hier aufgerufene Naeherung
	// DrawAutoaimTarget() setzte einen zweiten, roten Ring an die
	// Bildposition des Ziels — im Testbild (out/run/hud_custom640) waren
	// dadurch zwei Fadenkreuze gleichzeitig zu sehen.

	// Waehrend der Custom-Auswahl zeigt Retail nur das Panel und den gruenen
	// Hinweis; das normale Ammo-HUD wuerde den Text unten links verdecken.
	if (gpActiveSel && gpActiveSel != (WEAPON*)1)
	{
		DrawCustomizationPanel();
		if (m_pWeapon)
			DrawCustomizationHint(CustomKeywordForWeapon(m_pWeapon->szName));
		return true;
	}

	// Draw Weapon Menu
	DrawWList(flTime);

	// Waffen-Custom-Panel oben links (Retail FUN_10026440).
	DrawCustomizationPanel();

	// Draw ammo pickup history
	gHR.DrawAmmoHistory(flTime);

	if ((m_iFlags & HUD_ACTIVE) == 0)
		return false;

	if (!m_pWeapon)
		return false;

	WEAPON* pw = m_pWeapon; // shorthand

	// SPR_Draw Ammo
	if ((pw->iAmmoType < 0) && (pw->iAmmo2Type < 0))
		return false;


	int iFlags = DHN_DRAWZERO; // draw 0 values

	AmmoWidth = gHUD.GetSpriteRect(gHUD.m_HUD_number_0).right - gHUD.GetSpriteRect(gHUD.m_HUD_number_0).left;

	a = (int)V_max(MIN_ALPHA, m_fFade);

	if (m_fFade > 0)
		m_fFade -= (gHUD.m_flTimeDelta * 20);

	UnpackRGB(r, g, b, RGB_YELLOWISH);

	ScaleColors(r, g, b, a);

	y = ScreenHeight - gHUD.m_iFontHeight - gHUD.m_iFontHeight / 2;
	y += (int)(gHUD.m_iFontHeight * 0.2f);

	// Does weapon have any ammo at all?
	if (m_pWeapon->iAmmoType > 0)
	{
		int iIconWidth = m_pWeapon->rcAmmo.right - m_pWeapon->rcAmmo.left;

		if (pw->iClip >= 0)
		{
			// room for the number and the '|' and the current ammo

			x = ScreenWidth - (8 * AmmoWidth) - iIconWidth;
			x = gHUD.DrawHudNumber(x, y, iFlags | DHN_3DIGITS, pw->iClip, r, g, b);

			Rect rc;
			rc.top = 0;
			rc.left = 0;
			rc.right = AmmoWidth;
			rc.bottom = 100;

			int iBarWidth = AmmoWidth / 10;

			x += AmmoWidth / 2;

			UnpackRGB(r, g, b, RGB_YELLOWISH);

			// draw the | bar
			FillRGBA(x, y, iBarWidth, gHUD.m_iFontHeight, r, g, b, a);

			x += iBarWidth + AmmoWidth / 2;

			// GL Seems to need this
			ScaleColors(r, g, b, a);
			x = gHUD.DrawHudNumber(x, y, iFlags | DHN_3DIGITS, gWR.CountAmmo(pw->iAmmoType), r, g, b);
		}
		else
		{
			// Retail-Anordnung (Referenzbild 02-09-24, gemessen: Icon
			// x 1805-1840, Zahl x 1845-1885 bei 1920): Ammo-Icon LINKS,
			// Zahl rechts daneben, Block rechtsbuendig am Rand.
			const int iNumWidth = gHUD.GetNumWidth(gWR.CountAmmo(pw->iAmmoType),
												 iFlags | DHN_3DIGITS)
				* AmmoWidth;

			const int iRight = ScreenWidth - 4;
			int x = iRight - iNumWidth;

			if (m_pWeapon->hAmmo)
			{
				// Icon links neben die Zahl (vorher stand es rechts und lief
				// in den Bildrand; Logik und Kommentar widersprachen sich).
				const int iIconWidth = m_pWeapon->rcAmmo.right - m_pWeapon->rcAmmo.left;
				const int iOffset = (m_pWeapon->rcAmmo.bottom - m_pWeapon->rcAmmo.top) / 8;
				// Retail zeichnet die Munitionssymbole als beleuchtete Modelle
				// (models/<typ>ammo.mdl), nicht als gefaerbte Sprites. Die HUD-Tinte
				// (RGB_YELLOWISH) dunkelt die gerenderten Modell-Zellen ab, deshalb
				// weiss zeichnen; die Zahl behaelt ihre Farbe.
				SPR_Set(m_pWeapon->hAmmo, 255, 255, 255);
				SPR_DrawAdditive(0, x - iIconWidth - 4, y - iOffset, &m_pWeapon->rcAmmo);
			}

			x = gHUD.DrawHudNumber(x, y, iFlags | DHN_3DIGITS,
				gWR.CountAmmo(pw->iAmmoType), r, g, b);

			return true;
		}

		// Draw the ammo Icon
		int iOffset = (m_pWeapon->rcAmmo.bottom - m_pWeapon->rcAmmo.top) / 8;
		SPR_Set(m_pWeapon->hAmmo, 255, 255, 255);   // s. o.: Modell-Zellen ungefaerbt
		SPR_DrawAdditive(0, x, y - iOffset, &m_pWeapon->rcAmmo);
	}

	// Does weapon have seconday ammo?
	if (pw->iAmmo2Type > 0)
	{
		int iIconWidth = m_pWeapon->rcAmmo2.right - m_pWeapon->rcAmmo2.left;

		// Do we have secondary ammo?
		if ((pw->iAmmo2Type != 0) && (gWR.CountAmmo(pw->iAmmo2Type) > 0))
		{
			y -= gHUD.m_iFontHeight + gHUD.m_iFontHeight / 4;
			x = ScreenWidth - 4 * AmmoWidth - iIconWidth;
			x = gHUD.DrawHudNumber(x, y, iFlags | DHN_3DIGITS, gWR.CountAmmo(pw->iAmmo2Type), r, g, b);

			// Draw the ammo Icon
			SPR_Set(m_pWeapon->hAmmo2, 255, 255, 255);
			int iOffset = (m_pWeapon->rcAmmo2.bottom - m_pWeapon->rcAmmo2.top) / 8;
			SPR_DrawAdditive(0, x, y - iOffset, &m_pWeapon->rcAmmo2);
		}
	}
	return true;
}


//
// Draws the ammo bar on the hud
//
int DrawBar(int x, int y, int width, int height, float f)
{
	int r, g, b;

	if (f < 0)
		f = 0;
	if (f > 1)
		f = 1;

	if (0 != f)
	{
		// Retail __ftol sets the x87 rounding mode to truncate before FISTP;
		// the float-to-int cast below matches that conversion.
		int w = f * width;

		// Always show at least one pixel if we have ammo.
		if (w <= 0)
			w = 1;
		UnpackRGB(r, g, b, RGB_GREENISH);
		FillRGBA(x, y, w, height, r, g, b, 255);
		x += w;
		width -= w;
	}

	// Retail FUN_10024d70 fills the remainder with (R,G,B,A)=(255,255,128,128).
	FillRGBA(x, y, width, height, 255, 255, 128, 128);

	return (x + width);
}



void DrawAmmoBar(WEAPON* p, int x, int y, int width, int height)
{
	if (!p)
		return;

	if (p->iAmmoType != -1)
	{
		if (0 == gWR.CountAmmo(p->iAmmoType))
			return;

		float f = (float)gWR.CountAmmo(p->iAmmoType) / (float)p->iMax1;

		x = DrawBar(x, y, width, height, f);


		// Do we have secondary ammo too?

		if (p->iAmmo2Type != -1)
		{
			f = (float)gWR.CountAmmo(p->iAmmo2Type) / (float)p->iMax2;

			x += 5; //!!!

			DrawBar(x, y, width, height, f);
		}
	}
}




//
// Draw Weapon Menu
//
bool CHudAmmo::DrawWList(float flTime)
{
	// Diagnose (2026-11-30): Liste oeffnet/schliesst nur bei Zustandswechsel
	// loggen (sonst jede Sekunde eine Zeile in jedem normalen Lauf).
	if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f)
	{
		static WEAPON* s_pLastSel = (WEAPON*)-1;

		if (s_pLastSel != gpActiveSel)
		{
			s_pLastSel = gpActiveSel;
			gEngfuncs.Con_Printf("[list] sel=%s slot=%d\n",
				!gpActiveSel ? "NULL" : (gpActiveSel == (WEAPON*)1 ? "nur-balken" : gpActiveSel->szName),
				!gpActiveSel ? -1 : (gpActiveSel == (WEAPON*)1 ? -1 : gpActiveSel->iSlot));
		}
	}

	if (!gpActiveSel)
		return false;

	if (gpActiveSel == (WEAPON*)1)
		return true;

	const int slot = gpActiveSel->iSlot;
	if (slot < 0 || slot >= MAX_WEAPON_SLOT_COUNT)
		return false;

	if (!gWR.GetFirstPos(slot))
	{
		gpActiveSel = (WEAPON*)1;
		return true;
	}

	// Slot 9 ist das Customize-Menue. Retail zeigt es als zentriertes
	// Fenster mit den eigenen cust_-Grafiken (Nutzerbefund 2026-11-14);
	// die fruehere Darstellung als Liste am rechten Rand war falsch.
	if (slot == 9)
	{
		WEAPON* rgEntries[MAX_WEAPON_POSITIONS];
		int iCount = 0;
		const char* pszKeyword = m_pWeapon ? CustomKeywordForWeapon(m_pWeapon->szName) : nullptr;

		for (int iPos = 0; iPos < MAX_WEAPON_POSITIONS; ++iPos)
		{
			WEAPON* p = gWR.GetWeaponSlot(9, iPos);
			if (!p || p->iId == 0)
				continue;
			if (pszKeyword && !CustomNameMatches(p->szName, pszKeyword))
				continue;
			if (iCount >= MAX_WEAPON_POSITIONS)
				break;
			rgEntries[iCount++] = p;
		}

		if (iCount <= 0)
		{
			gpActiveSel = (WEAPON*)1;
			return true;
		}

		// Anzeigename fuer Eintraege ohne eigene Grafik (z. B.
		// cust_2ShotgunShells: die Retail-.txt ist leer, es gibt kein Sprite).
		// "cust_2ShotgunShells" -> "SHOTGUN SHELLS".
		char szLabels[MAX_WEAPON_POSITIONS][48];
		int iRowHeight[MAX_WEAPON_POSITIONS];
		int iRowWidth[MAX_WEAPON_POSITIONS];
		int iMaxWidth = 0;
		int iContentHeight = 0;

		for (int i = 0; i < iCount; ++i)
		{
			WEAPON* p = rgEntries[i];
			const Rect& rc = p->hInactive ? p->rcInactive : p->rcActive;
			const HSPRITE sprite = p->hInactive ? p->hInactive : p->hActive;
			const int iWidth = sprite ? rc.right - rc.left : 0;
			const int iHeight = sprite ? rc.bottom - rc.top : 0;

			szLabels[i][0] = '\0';
			if (!sprite)
			{
				// Feste Beschriftungen fuer die bekannten cust_-Eintraege.
				// Die generische CamelCase-Trennung zerlegte "ShotgunShells"
				// in "SHOT GUN SHELLS" (Bild custom_shells), weil auch das
				// "G" eines einzelnen Wortes als Wortanfang gilt.
				static const struct { const char* pszName; const char* pszLabel; }
					s_rgCustomLabels[] =
				{
					{ "cust_1ShotgunSpread",       "SPREAD" },
					{ "cust_2ShotgunShells",       "SHOTGUN SHELLS" },
					{ "cust_1BeamFrequency",       "FREQUENCY" },
					{ "cust_2BeamCurrent",         "CURRENT" },
					{ "cust_3BeamVoltage",         "VOLTAGE" },
					{ "cust_1MinigunSpin",         "SPIN UP" },
					{ "cust_2MinigunCooled",       "COOLED" },
					{ "cust_1GaussPistolFireType", "FIRE TYPE" },
					{ "cust_2GaussPistolSniper",   "SNIPER" },
					{ "cust_1DmlLaunch",           "LAUNCH" },
					{ "cust_1DmlStyle",            "STYLE" },
					{ "cust_2DmlFlightpath",       "FLIGHT PATH" },
					{ "cust_2DmlSpread",           "SPREAD" },
					{ "cust_3DmlDetonate",         "DETONATE" },
					{ "cust_4DmlPayload",          "PAYLOAD" },
					{ "cust_2ChemAcid",            "ACID" },
					{ "cust_3ChemBase",            "BASE" },
					{ "cust_4ChemNuet",            "NEUTRAL" },
					{ "cust_1SPChemicalGunPressure", "PRESSURE" },
					{ "cust_1fistsKnife",          "KNIFE" },
				};

				bool bMapped = false;
				for (const auto& entry : s_rgCustomLabels)
				{
					if (strcmp(p->szName, entry.pszName) == 0)
					{
						strncpy(szLabels[i], entry.pszLabel, sizeof(szLabels[i]) - 1);
						szLabels[i][sizeof(szLabels[i]) - 1] = '\0';
						bMapped = true;
						break;
					}
				}

				if (!bMapped)
				{
					const char* pszName = p->szName;
					if (strncmp(pszName, "cust_", 5) == 0 && pszName[5] != '\0')
						pszName += 6; // Optionsziffer ueberspringen

					int j = 0;
					for (const char* q = pszName; *q && j < (int)sizeof(szLabels[i]) - 2; ++q)
					{
						if (isupper((unsigned char)*q) && q != pszName
							&& islower((unsigned char)q[-1]))
							szLabels[i][j++] = ' ';
						szLabels[i][j++] = (char)toupper((unsigned char)*q);
					}
					szLabels[i][j] = '\0';
				}
			}

			iRowWidth[i] = sprite ? iWidth : (int)strlen(szLabels[i]) * 8;
			iRowHeight[i] = sprite ? iHeight : gHUD.m_iFontHeight;

			if (iRowWidth[i] > iMaxWidth)
				iMaxWidth = iRowWidth[i];
			iContentHeight += iRowHeight[i] + 10;
		}

		const int iPad = 16;
		const int iPanelWidth = iMaxWidth + iPad * 2;
		const int iPanelHeight = iContentHeight + iPad * 2 - 10;
		const int iPanelX = (ScreenWidth - iPanelWidth) / 2;
		const int iPanelY = (ScreenHeight - iPanelHeight) / 2;

		int r, g, b;
		UnpackRGB(r, g, b, RGB_YELLOWISH);

		// Fenster: dunkler Hintergrund, doppelter Rahmen
		FillRGBA(iPanelX, iPanelY, iPanelWidth, iPanelHeight, 0, 0, 0, 210);
		FillRGBA(iPanelX, iPanelY, iPanelWidth, 2, r, g, b, 255);
		FillRGBA(iPanelX, iPanelY + iPanelHeight - 2, iPanelWidth, 2, r, g, b, 255);
		FillRGBA(iPanelX, iPanelY, 2, iPanelHeight, r, g, b, 255);
		FillRGBA(iPanelX + iPanelWidth - 2, iPanelY, 2, iPanelHeight, r, g, b, 255);
		FillRGBA(iPanelX + 3, iPanelY + 3, iPanelWidth - 6, 1, r, g, b, 90);
		FillRGBA(iPanelX + 3, iPanelY + iPanelHeight - 4, iPanelWidth - 6, 1, r, g, b, 90);

		int y = iPanelY + iPad;
		for (int i = 0; i < iCount; ++i)
		{
			WEAPON* p = rgEntries[i];
			const bool selected = gpActiveSel == p;

			int rr, gg, bb;
			UnpackRGB(rr, gg, bb, RGB_YELLOWISH);
			if (!selected)
				ScaleColors(rr, gg, bb, 176);

			if (selected)
			{
				// Auswahl: heller Balken am linken Rand plus Zeilen-Hervorhebung
				FillRGBA(iPanelX + 6, y - 3, iPanelWidth - 12, iRowHeight[i] + 6, r, g, b, 40);
				FillRGBA(iPanelX + 6, y - 3, 4, iRowHeight[i] + 6, r, g, b, 255);
			}

			const HSPRITE sprite = selected ? (p->hActive ? p->hActive : p->hInactive)
											: (p->hInactive ? p->hInactive : p->hActive);
			if (sprite)
			{
				const Rect& rc = (sprite == p->hActive) ? p->rcActive : p->rcInactive;
				const int iWidth = rc.right - rc.left;
				const int x = iPanelX + (iPanelWidth - iWidth) / 2;
				SPR_Set(sprite, rr, gg, bb);
				SPR_DrawAdditive(0, x, y, &rc);
			}
			else
			{
				const int xText = iPanelX + (iPanelWidth - iRowWidth[i]) / 2;
				gHUD.DrawHudString(xText, y, iPanelX + iPanelWidth - iPad,
					szLabels[i], rr, gg, bb);
			}

			y += iRowHeight[i] + 10;
		}

		return true;
	}

	// Retail FUN_10024ef0:
	// - gewaehlter Slot zuerst: glow_*-Halo gruen (0,255,0) additiv,
	//   an x = ScreenWidth-0x100 / -0x80, y = slot*0x3c / slot*0x1e.
	// - danach alle Slots 0..8: glow_*_no-Symbol (Detail) weiss additiv.
	// - Klammern glow_bracketleft/right animiert (Frame 0..4, 0.1 s),
	//   links x+0x1e (schmal +0x0d), rechts ScreenWidth-0x3c (-0x19).
	const bool bWide = ScreenWidth >= 0x281;
	const int iListX = ScreenWidth - (bWide ? 0x100 : 0x80);
	const int iRowStep = bWide ? 0x3c : 0x1e;
	const int iBracketFrame = ((int)(gHUD.m_flTime * 10.0f)) % 5;
	const int iSelSlot = gpActiveSel->iSlot;

	if (iSelSlot >= 0 && iSelSlot < 9 && m_HUD_glowWeapon[iSelSlot] >= 0)
	{
		const int iIdx = m_HUD_glowWeapon[iSelSlot];
		const HSPRITE hHalo = gHUD.GetSprite(iIdx);
		if (hHalo)
		{
			const Rect& rcHalo = gHUD.GetSpriteRect(iIdx);
			SPR_Set(hHalo, 0, 255, 0);
			SPR_DrawAdditive(0, iListX, iSelSlot * iRowStep, &rcHalo);
		}
	}

	for (int iSlot = 0; iSlot < 9; ++iSlot)
	{
		WEAPON* p = (gpActiveSel->iSlot == iSlot) ? gpActiveSel : gWR.GetWeaponSlot(iSlot, 0);
		if (!p || p->iId == 0)
		{
			// Testtreiber: gm_test_list >= 2 zeigt alle 9 Slots zum Bildabgleich.
			if (gEngfuncs.pfnGetCvarFloat("gm_test_list") < 2.0f)
				continue;
			static WEAPON s_Dummy;
			s_Dummy.iId = 1;
			p = &s_Dummy;
		}
		const bool selected = (gpActiveSel == p);
		const int iGlowIdx = m_HUD_glowWeaponNo[iSlot];
		if (iGlowIdx < 0)
			continue;
		const HSPRITE hGlow = gHUD.GetSprite(iGlowIdx);
		if (!hGlow)
			continue;
		const Rect& rc = gHUD.GetSpriteRect(iGlowIdx);
		SPR_Set(hGlow, 255, 255, 255);
		SPR_DrawAdditive(0, iListX, iSlot * iRowStep, &rc);
		if (selected)
		{
			int gr, gg, gb;
			UnpackRGB(gr, gg, gb, RGB_GREENISH);
			const int iLeft = iListX + (bWide ? 0x1e : 0x0d);
			const int iRight = ScreenWidth - (bWide ? 0x3c : 0x19);
			const int iY = iSlot * iRowStep;
			if (m_HUD_glowBracketLeft >= 0)
			{
				const Rect& rl = gHUD.GetSpriteRect(m_HUD_glowBracketLeft);
				SPR_Set(gHUD.GetSprite(m_HUD_glowBracketLeft), gr, gg, gb);
				SPR_DrawAdditive(iBracketFrame, iLeft, iY, &rl);
			}
			if (m_HUD_glowBracketRight >= 0)
			{
				const Rect& rr = gHUD.GetSpriteRect(m_HUD_glowBracketRight);
				SPR_Set(gHUD.GetSprite(m_HUD_glowBracketRight), gr, gg, gb);
				SPR_DrawAdditive(iBracketFrame, iRight, iY, &rr);
			}
		}
	}

	return true;
}


/* =================================
	GetSpriteList

Finds and returns the matching 
sprite name 'psz' and resolution 'iRes'
in the given sprite list 'pList'
iCount is the number of items in the pList
================================= */
client_sprite_t* GetSpriteList(client_sprite_t* pList, const char* psz, int iRes, int iCount)
{
	if (!pList)
		return NULL;

	int i = iCount;
	client_sprite_t* p = pList;

	while (0 != i--)
	{
		if ((p->iRes == iRes) && (0 == strcmp(psz, p->szName)))
			return p;
		p++;
	}

	return NULL;
}

//=========================================================
// Waffen-Custom-Panel oben links (Retail FUN_10026440, Gauss-Pfad).
//
// Static belegt am Retail-Client (rea, cl_dlls/client.dll):
//  - Labels sind vier Spalten aus hud.txt: pulse/charge/rapid (+Act-Varianten)
//    und sniper/rapidSnipe; gezeichnet mit SPR_DrawHUD(frame=0, x, y, rect).
//  - y ist konstant 0x23 (35).
//  - Basis-x = ScreenWidth/2 + (pulse.left - pulse.right) * 3 / 2
//    (im Decompilat: (*piVar5 - piVar5[1]) * 3 / 2 + ScreenWidth/2).
//  - Stufen-Offsets ab 640 px: 0 / 64 / 124 / 175, darunter 0 / 32 / 62 / 87
//    (Decompilat: (bWide-1 & 0x20)+0x20, (bWide-1 & 0x3e)+0x3e, ...).
//  - Der aktive Eintrag wird durch die *Act-Variante ersetzt (dort: SetSpriteColor
//    + SpriteDraw mit dem Act-Index).
// Nicht belegt: der Schieber unter den Labels (g_bar/g_slider) — im Decompilat
// von FUN_10026440 nicht enthalten; Position aus dem Referenzbild abgeleitet.
//=========================================================
//------------------------------------------------------------------------
// Beam-/DML-Paneltexte aus text/configtext.txt.
// Retail sucht die Texte per FUN_1003d590: Schluessel "#<name>_config", der
// Wert steht in der Folgezeile ("range_config" -> "RANGE:", "medium_beam_config"
// -> "MEDIUM BEAM"). Die Retail-Tabelle liegt unter text/configtext.txt im Mod.
//------------------------------------------------------------------------
#define MAX_CONFIG_TEXT_ENTRIES 64

struct ConfigTextEntry
{
	char szKey[40];
	char szValue[64];
};

static const char* ConfigTextValue(const char* pszKey)
{
	static ConfigTextEntry s_rgEntries[MAX_CONFIG_TEXT_ENTRIES];
	static int s_iCount = -1;

	if (s_iCount < 0)
	{
		s_iCount = 0;

		int iLength = 0;
		char* pFile = (char*)gEngfuncs.COM_LoadFile("text/configtext.txt", 5, &iLength);

		if (!pFile)
		{
			gEngfuncs.Con_Printf("[custom] text/configtext.txt nicht ladbar\n");
			return nullptr;
		}

		char szKey[40] = "";
		char* p = pFile;
		char* pEnd = pFile + iLength;

		while (p < pEnd && s_iCount < MAX_CONFIG_TEXT_ENTRIES)
		{
			char* pLine = p;

			while (p < pEnd && *p != '\n')
				++p;

			if (p < pEnd)
				*p++ = '\0';
			else
				pEnd = p;

			// CR/Leerzeichen am Zeilenende entfernen
			int iLen = (int)strlen(pLine);
			while (iLen > 0 && (pLine[iLen - 1] == '\r' || pLine[iLen - 1] == ' '))
				pLine[--iLen] = '\0';

			if (pLine[0] == '#')
			{
				strncpy(szKey, pLine + 1, sizeof szKey - 1);
				szKey[sizeof szKey - 1] = '\0';
			}
			else if (pLine[0] != '\0' && szKey[0] != '\0')
			{
				strncpy(s_rgEntries[s_iCount].szKey, szKey, sizeof s_rgEntries[0].szKey - 1);
				s_rgEntries[s_iCount].szKey[sizeof s_rgEntries[0].szKey - 1] = '\0';
				strncpy(s_rgEntries[s_iCount].szValue, pLine, sizeof s_rgEntries[0].szValue - 1);
				s_rgEntries[s_iCount].szValue[sizeof s_rgEntries[0].szValue - 1] = '\0';
				++s_iCount;
				szKey[0] = '\0';
			}
		}

		gEngfuncs.COM_FreeFile(pFile);
	}

	for (int i = 0; i < s_iCount; ++i)
	{
		if (0 == strcmp(s_rgEntries[i].szKey, pszKey))
			return s_rgEntries[i].szValue;
	}

	return nullptr;
}

// Retail setzt den Schluessel als "%s_config" zusammen (FUN_1003ba20).
static const char* ConfigTextForName(const char* pszName)
{
	char szKey[40];
	snprintf(szKey, sizeof szKey, "%s_config", pszName);
	return ConfigTextValue(szKey);
}

// Retail-Panels Beam (FUN_1003dda0) und DML (FUN_1003db90) sind VGUI-Textlisten
// (Schemes "Dml Title Text" = Label, "Dml Sel" = gewaehlte Zeile). Der Port
// zeichnet Label und aktiven Wert als HUD-Text. Vermessung der Retail-
// Ausschnitte: Beam 02-02-50 (Label x36, Wert x193) und DML 01-39-03
// (Label x50, Wert x207) haben beide Spaltenabstand 157 px bei gleicher
// Glyphenhoehe; der Port zeichnete 28/164 (136 px). Der Port nutzt die
// HUD-Schrift statt Arial/Verdana 20.
static void DrawConfigTextPanel(const char* const* ppszLabelNames,
	const char* const* ppszOptions, const int* piIds, int iRows)
{
	// Letzter geloggter Wert je Zeile (-1 = noch keiner), Logbuchung nur bei Wechsel.
	static int s_rgLastValue[16] = { -1, -1, -1, -1, -1, -1, -1, -1,
		-1, -1, -1, -1, -1, -1, -1, -1 };
	const bool bDbg = gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f;

	const int iLabelX = 28;
	const int iValueX = iLabelX + 156;
	const int iStep = gHUD.m_iFontHeight;
	int iY = 20;

	for (int i = 0; i < iRows; ++i)
	{
		const int iId = piIds[i];
		int iValue = (iId >= 0 && iId < 48) ? g_rgSliderValues[iId] : 0;

		// Retail bezieht den Wert per SliderX vom Server; ohne Wert zeigt der
		// Port die erste Option (Retail-Kindindex beginnt bei 1).
		if (iValue < 1 || iValue > 4)
			iValue = 1;

		const char* pszLabel = ConfigTextForName(ppszLabelNames[i]);
		const char* pszOption = ppszOptions[i * 4 + (iValue - 1)];
		const char* pszValue = pszOption ? ConfigTextForName(pszOption) : nullptr;

		const bool bSel = (gpActiveSel && gpActiveSel != (WEAPON*)1 && gpActiveSel->iId == iId);
		// Retail 02-02-50/01-39-03: nicht gewaehlte Zeilen weiss, die
		// gewaehlte Zeile kraeftig gruen (vorher alle Zeilen blassgruen
		// 210/255/210, dadurch kein Kontrast zur gruenen Auswahl).
		const int r = bSel ? 0 : 235;
		const int g = 255;
		const int b = bSel ? 0 : 235;

		if (pszLabel)
			gHUD.DrawHudString(iLabelX, iY, iValueX - 4, pszLabel, r, g, b);

		if (pszValue)
			gHUD.DrawHudString(iValueX, iY, ScreenWidth - 4, pszValue, r, g, b);

		if (bDbg && i < 16 && s_rgLastValue[i] != iValue)
		{
			s_rgLastValue[i] = iValue;
			gEngfuncs.Con_Printf("[custom] panel %s: zeile=%d id=%d wert=%d label=%s wert-text=%s\n",
				ppszLabelNames[0], i, iId, iValue,
				pszLabel ? pszLabel : "(fehlt)", pszValue ? pszValue : "(fehlt)");
		}

		iY += iStep;
	}
}

static void DrawClippedHudSprite(HSPRITE hSprite, int x, int y, const Rect& rc,
	int iClipWidth, int r, int g, int b)
{
	if (!hSprite || iClipWidth <= 0)
		return;

	Rect rcClip = rc;
	const int iWidth = rc.right - rc.left;

	if (iClipWidth < iWidth)
		rcClip.right = rc.left + iClipWidth;

	SPR_Set(hSprite, r, g, b);
	SPR_DrawAdditive(0, x, y, &rcClip);
}

void CHudAmmo::DrawCustomizationHint(const char* pszKeyword)
{
	// Retail 01-46-01 / 01-43-19: gruener vierzeiliger Hinweis unten links,
	// nur solange die Custom-Auswahl aktiv ist. Die letzte Zeile haengt vom
	// Waffenmodus ab: Gauss zeigt CHARGE MODE, die uebrigen Rapid-Fire-Waffen
	// RAPID FIRE MODE. Weitere Modusnamen sind nicht belegt.
	const bool bGauss = pszKeyword && 0 == strcmp(pszKeyword, "gauss");
	const int iLineHeight = (ScreenHeight >= 600) ? 12 : 10;
	const int iX = 2;
	const int iYOffset = 140;
	int iY = ScreenHeight - (4 * iLineHeight + iYOffset);

	gHUD.DrawHudString(iX, iY, ScreenWidth, "PRESS YOUR WEAPON CUSTOMIZATION KEY", 0, 255, 0);
	iY += iLineHeight;
	gHUD.DrawHudString(iX, iY, ScreenWidth, "TO ACTIVATE YOUR CUSTOMIZING MENU.", 0, 255, 0);
	iY += iLineHeight;
	gHUD.DrawHudString(iX, iY, ScreenWidth, "PRESS YOUR NEXT OR PREVIOUS WEAPON", 0, 255, 0);
	iY += iLineHeight;
	gHUD.DrawHudString(iX, iY, ScreenWidth,
		bGauss ? "KEYS TO SELECT CHARGE MODE." : "KEYS TO SELECT RAPID FIRE MODE.",
		0, 255, 0);
}

void CHudAmmo::DrawCustomizationPanel()
{
	const bool bDbg = gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f;

	if (bDbg)
	{
		static float s_flLastDbg = -1.0f;
		if (gHUD.m_flTime - s_flLastDbg > 1.0f)
		{
			s_flLastDbg = gHUD.m_flTime;
			gEngfuncs.Con_Printf("[dbg] panel entry: waffe=%s dead=%d hidehud=0x%x\n",
				m_pWeapon ? m_pWeapon->szName : "(keine)", gHUD.m_fPlayerDead,
				gHUD.m_iHideHUDDisplay);
		}
	}

	if (!m_pWeapon || gHUD.m_fPlayerDead)
		return;

	if ((gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL)) != 0)
		return;

	const char* pszKeyword = CustomKeywordForWeapon(m_pWeapon->szName);

	if (bDbg)
	{
		static float s_flLastDbg2 = -1.0f;
		if (gHUD.m_flTime - s_flLastDbg2 > 1.0f)
		{
			s_flLastDbg2 = gHUD.m_flTime;
			gEngfuncs.Con_Printf("[dbg] panel keyword: %s\n", pszKeyword ? pszKeyword : "(keins)");
		}
	}

	if (!pszKeyword)
		return;

	// Hinweis wird im Draw-Pfad nach dem Panel gezeichnet, damit das
	// Ammo-HUD ihn nicht ueberdeckt (siehe CHudAmmo::Draw).

	// Chem-Panel (Retail FUN_10025c30, siehe findings/client/hud_referenzbilder:
	// x-Formel aus der Bildbreite + 0xc3, y = 0x36, Zeilenschritt 44 px ab
	// 640er Breite (10 + 0x14 + 0xe), sonst 24.
	if (0 == strcmp(pszKeyword, "chem"))
	{
		static const int s_rgChemIds[4] = { 0x18, 0x19, 0x1a, 0x1b }; // Acid, Neut, Base, Pressure
		static const char* s_rgChemNames[4] = { "cust_2ChemAcid", "cust_4ChemNuet",
			"cust_3ChemBase", "cust_1SPChemicalGunPressure" };

		int iBase = 0x32;
		if (ScreenWidth > 640)
			iBase = 0xd6;
		if (ScreenWidth == 640)
			iBase += 0x82;

		int iX = iBase + 0xc3;
		if (ScreenWidth > 800)
			iX = iBase + 0x159;
		if (ScreenWidth > 1200)
			iX += 100;

		const int iStep = (ScreenWidth >= 640) ? 30 : 16;
		int iY = 0x36;

		for (int i = 0; i < 4; ++i)
		{
			// Slot-9-Eintrag des Reglers suchen (Sprite + Aktivstatus).
			WEAPON* p = NULL;

			for (int iPos = 0; iPos < MAX_WEAPON_POSITIONS; ++iPos)
			{
				WEAPON* pCandidate = gWR.GetWeaponSlot(9, iPos);
				if (pCandidate && pCandidate->iId == s_rgChemIds[i])
				{
					p = pCandidate;
					break;
				}
			}

			if (!p)
			{
				iY += iStep;
				continue;
			}

			const HSPRITE sprite = p->hInactive ? p->hInactive : p->hActive;
			if (!sprite)
			{
				iY += iStep;
				continue;
			}

			const Rect& rc = p->hInactive ? p->rcInactive : p->rcActive;
			const bool bActive = (gpActiveSel == p);

			// Retail-Referenz 02-03-37: lange Kapsel aus den drei 32-px-
			// Vial-Stuecken (vial_e* leer = gelbe Kontur, vial_f* gefuellt =
			// Reglerfarbe), Fuellstand anteilig zum Wert (1..4). Die
			// bisherige Naeherung mit g_bar (10 kleine Becher) und
			// g_slider/g_arrow traf die Bildvorlage sichtbar nicht.
			// Farben aus dem Referenzbild gemessen: Acid gruen, Neutral
			// blau, Base rot/salmon; PRESSURE ist eine gelbe Lineal-Leiste
			// (chem_bar/hud_rule). Das frueher aus dem Dekompilat notierte
			// Base=gruen widerspricht 02-03-37 (dort klar rot).
			static const int s_rgChemColor[4][3] = {
				{ 0, 200, 0 }, { 30, 60, 240 }, { 240, 110, 90 }, { 230, 220, 90 }
			};
			static const char* const s_rgChemPieceFull[3] = { "vial_fl", "vial_fc", "vial_fr" };
			static const char* const s_rgChemPieceEmpty[3] = { "vial_el", "vial_ec", "vial_er" };

			const int iCr = s_rgChemColor[i][0];
			const int iCg = s_rgChemColor[i][1];
			const int iCb = s_rgChemColor[i][2];
			static const int s_rgChemLabelOffsetsHigh[4] = { 94, 25, 89, 6 };
			static const int s_rgChemLabelOffsetsLow[4] = { 43, 11, 39, 3 };
			const int iLabelOffset = (ScreenWidth > 640)
				? s_rgChemLabelOffsetsHigh[i] : s_rgChemLabelOffsetsLow[i];
			// Die cgun-Labelzelle ist rechtsbuendig (Textenden bei x=165);
			// Retail linksbuendig ab Kapselstart+72 px. Deshalb die jeweilige
			// Text-Bounding-Box links an setzen.
			const int iTextX = iX + ((ScreenWidth > 640) ? 72 : 36) - iLabelOffset;
			// In 02-03-37 liegen die vier Zeilen ~30 px auseinander
			// (nicht 44 px); der Labeltext beginnt ~72 px ab Kapselstart
			// und liegt damit ueber dem gelben Endstueck der Kapsel.
			const int iBarY = iY;

			if (i < 3)
			{
				const int iFirst = gHUD.GetSpriteIndex(s_rgChemPieceEmpty[0]);

				if (iFirst >= 0)
				{
					const Rect& rcFirst = gHUD.GetSpriteRect(iFirst);
					const int iTileW = rcFirst.right - rcFirst.left;
					const int iTileH = rcFirst.bottom - rcFirst.top;

					// Leere Kapsel als gelbe Kontur
					for (int k = 0; k < 3; ++k)
					{
						const int iIdx = gHUD.GetSpriteIndex(s_rgChemPieceEmpty[k]);

						if (iIdx >= 0)
						{
							SPR_Set(gHUD.GetSprite(iIdx), 245, 190, 50);
							SPR_DrawAdditive(0, iX + k * iTileW, iBarY, &gHUD.GetSpriteRect(iIdx));
						}
					}

					// Gefuellter Anteil: Wert 1..4 -> 1/4..4/4 der Kapsel
					int iVal = (s_rgChemIds[i] >= 0 && s_rgChemIds[i] < 48)
						? g_rgSliderValues[s_rgChemIds[i]]
						: 0;

					if (iVal < 1)
						iVal = 1;
					if (iVal > 4)
						iVal = 4;

					int iFillW = (iTileW * 3 * iVal) / 4;

					for (int k = 0; k < 3 && iFillW > 0; ++k)
					{
						const int iIdx = gHUD.GetSpriteIndex(s_rgChemPieceFull[k]);

						if (iIdx >= 0)
						{
							const int iClip = V_min(iTileW, iFillW);

							DrawClippedHudSprite(gHUD.GetSprite(iIdx), iX + k * iTileW,
								iBarY, gHUD.GetSpriteRect(iIdx), iClip, iCr, iCg, iCb);
						}

						iFillW -= iTileW;
					}

					(void)iTileH;
				}
			}
			else
			{
				// PRESSURE: gelbe Lineal-Leiste (hud_rule/chem_bar) ueber
				// die vier Kapselbreiten, Label liegt darueber.
				const int iRuleIdx = gHUD.GetSpriteIndex("chem_bar");

				if (iRuleIdx >= 0)
				{
					const Rect& rcRule = gHUD.GetSpriteRect(iRuleIdx);
					const int iRuleW = rcRule.right - rcRule.left;

					for (int k = 0; k < 4; ++k)
					{
						SPR_Set(gHUD.GetSprite(iRuleIdx), iCr, iCg, iCb);
						SPR_DrawAdditive(0, iX + k * iRuleW, iY + 10, &rcRule);
					}
				}
			}

			// Label rechts von der Kapsel (aktive Zeile in Reglerfarbe,
			// sonst weiss); liegt wie im Foto ueber dem Kapsel-Endstueck.
			if (bActive)
				SPR_Set(sprite, iCr, iCg, iCb);
			else
				SPR_Set(sprite, 235, 235, 235);

			SPR_DrawAdditive(0, iTextX, iY - 4, &rc);

			if (bDbg && gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f)
			{
				static bool s_bChemLogged = false;
				if (!s_bChemLogged)
				{
					gEngfuncs.Con_Printf("[test] panel chem: i=%d name=%s x=%d y=%d w=%d h=%d aktiv=%d\n",
						i, s_rgChemNames[i], iX, iY, rc.right - rc.left, rc.bottom - rc.top, bActive ? 1 : 0);
					if (i == 3)
						s_bChemLogged = true;
				}
			}

			iY += iStep;
		}

		return;
	}

	// Beam-Panel (Retail FUN_1003dda0, Texte text/configtext.txt): Zeilen
	// RANGE/POWER/ACCURACY/LIGHTNING. Retail liest die Werte aus drei
	// Anpassungs-Items (Eintraege 2/3/4 der Client-Tabelle 0x100838f0,
	// Feld +0x130): Frequency -> RANGE, Current -> POWER und ACCURACY,
	// Voltage -> LIGHTNING. Optionsreihenfolge wie in der Retail-Pointertabelle
	// 0x10079860 (Accuracy absteigend, Lightning mit NONE).
	if (0 == strcmp(pszKeyword, "beam"))
	{
		static const char* const s_rgBeamLabels[4] = { "range", "power", "accuracy", "lightning" };
		static const char* const s_rgBeamOptions[4 * 4] = {
			"touch_tazer", "short_tazer", "medium_beam", "long_beam",
			"low", "medium", "high", "highest",
			"highest", "high", "medium", "low",
			"beam", "chain", "ball", "none"
		};
		static const int s_rgBeamIds[4] = { 2, 3, 3, 4 }; // cust_1BeamFrequency, cust_2BeamCurrent (2x), cust_3BeamVoltage

		DrawConfigTextPanel(s_rgBeamLabels, s_rgBeamOptions, s_rgBeamIds, 4);
		return;
	}

	// DML-Panel (Retail FUN_1003db90): Zeilen LAUNCH/FLIGHTPATH/DETONATE/PAYLOAD,
	// Werte aus den Items 9..12 (cust_1DMLLaunch..cust_4DMLPayload), Reihenfolge
	// aus der Retail-Pointertabelle 0x10079810.
	if (0 == strcmp(pszKeyword, "dml"))
	{
		static const char* const s_rgDmlLabels[4] = { "launch", "flightpath", "trigger", "payload" };
		static const char* const s_rgDmlOptions[4 * 4] = {
			"fired", "targetted", nullptr, nullptr,
			"guided", "homing", "spiral", nullptr,
			"impact", "proximity", "timed", "tripped",
			"explosive", "cluster", nullptr, nullptr
		};
		static const int s_rgDmlIds[4] = { 9, 10, 11, 12 };

		// Retail 01-38-37/01-38-59: die separate Waffe weapon_dmlGrenade
		// zeigt nur zwei Zeilen DETONATE/PAYLOAD (eigene Zeichenroutine
		// FUN_100263a0), der Launcher weapon_dml vier Zeilen (FUN_100262c0).
		if (0 == strcmp(m_pWeapon->szName, "weapon_dmlGrenade") ||
			0 == strcmp(m_pWeapon->szName, "weapon_dmlgrenade"))
		{
			static const char* const s_rgDmlGrenLabels[2] = { "trigger", "payload" };
			static const char* const s_rgDmlGrenOptions[2 * 4] = {
				"impact", "proximity", "timed", "tripped",
				"explosive", "cluster", nullptr, nullptr
			};
			static const int s_rgDmlGrenIds[2] = { 11, 12 };

			DrawConfigTextPanel(s_rgDmlGrenLabels, s_rgDmlGrenOptions,
				s_rgDmlGrenIds, 2);
			return;
		}

		DrawConfigTextPanel(s_rgDmlLabels, s_rgDmlOptions, s_rgDmlIds, 4);
		return;
	}

	if (0 != strcmp(pszKeyword, "gauss"))
		return;

	// Passenden Slot-9-Eintrag (cust_1GaussPistolFireType) suchen; sein
	// SliderX-Wert ist die gewaehlte Stufe.
	WEAPON* pEntry = NULL;
	int iId = -1;

	for (int iPos = 0; iPos < MAX_WEAPON_POSITIONS; ++iPos)
	{
		WEAPON* p = gWR.GetWeaponSlot(9, iPos);

		if (p && p->iId != 0 && CustomNameMatches(p->szName, pszKeyword))
		{
			pEntry = p;
			iId = p->iId;
			break;
		}
	}

	if (!pEntry)
		return;

	int iMode = (iId >= 0 && iId < 48) ? g_rgSliderValues[iId] : 0;

	if (iMode < 1 || iMode > 4)
		iMode = 4; // Retail-Fallback DAT_10089824 = 4

	static const char* s_rgInactive[4] = { "pulse", "charge", "rapid", "sniper" };
	static const char* s_rgActive[4] = { "pulseAct", "chargeAct", "rapidAct", "sniperAct" };
	static const int s_rgOffsetWide[4] = { 0, 64, 124, 175 };
	static const int s_rgOffsetSmall[4] = { 0, 32, 62, 87 };

	const int iPulse = gHUD.GetSpriteIndex("pulse");

	if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f)
	{
		static bool s_bDumped = false;

		if (!s_bDumped)
		{
			static const char* s_rgProbe[] = { "pulse", "pulseAct", "charge", "chargeAct",
				"rapid", "rapidAct", "rapidSnipe", "rapidSnipeAct", "sniper", "sniperAct",
				"malfunction", "armor_graph", "health_pulse", "number_0" };
			for (const char* pszProbe : s_rgProbe)
				gEngfuncs.Con_Printf("[dbg]   %-14s idx=%d\n", pszProbe, gHUD.GetSpriteIndex(pszProbe));
			s_bDumped = true;
		}
	}

	if (iPulse < 0)
		return;

	const Rect& rcPulse = gHUD.GetSpriteRect(iPulse);
	const int iBaseX = ScreenWidth / 2 + (rcPulse.left - rcPulse.right) * 3 / 2;
	const int iY = 0x23;
	const bool bWide = ScreenWidth > 640;
	const int* pOffsets = bWide ? s_rgOffsetWide : s_rgOffsetSmall;

	for (int i = 0; i < 4; ++i)
	{
		const char* pszName = (iMode == i + 1) ? s_rgActive[i] : s_rgInactive[i];
		const int idx = gHUD.GetSpriteIndex(pszName);

		if (idx < 0)
		{
			if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f)
				gEngfuncs.Con_Printf("[test] panel label %d: name=%s idx=%d FEHLT\n", i, pszName, idx);
			continue;
		}

		Rect& rc = gHUD.GetSpriteRect(idx);

		if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f)
		{
			static int s_iLastDbgMode = -1;

			if (s_iLastDbgMode != iMode)
				gEngfuncs.Con_Printf("[test] panel label %d: name=%s idx=%d rect=%d,%d,%d,%d x=%d\n",
					i, pszName, idx, rc.left, rc.top, rc.right, rc.bottom, iBaseX + pOffsets[i]);

			if (i == 3)
				s_iLastDbgMode = iMode;
		}

		// Retail 01-46-01: die aktive Stufe ist weiss und deutlich heller
		// (CHARGE mean 211, max 255), die uebrigen Labels grau (mean ~183);
		// kein Orange. Das fruehere 255/160/0 kam aus der HUD-Ziffernfarbe
		// und widerspricht dem Referenzbild.
		if (iMode == i + 1)
			SPR_Set(gHUD.GetSprite(idx), 255, 255, 255);
		else
			SPR_Set(gHUD.GetSprite(idx), 200, 200, 200);

		SPR_DrawAdditive(0, iBaseX + pOffsets[i], iY, &rc);

		// Log ueber gm_info, nicht ueber gm_test_custom: der Testmodus
		// bestaetigt das Menue selbst und ueberschreibt damit den Modus.
		// Nur beim aktiven Label loggen, sonst steht dort der Index des
		// zuletzt gezeichneten (falschen) Labels.
		if (gEngfuncs.pfnGetCvarFloat("gm_info") > 0.0f && iMode == i + 1)
		{
			static int s_iLastLoggedMode = -1;

			if (s_iLastLoggedMode != iMode)
			{
				gEngfuncs.Con_Printf("[test] panel gauss: base=%d y=%d mode=%d id=%d aktiv=%s idx=%d\n",
					iBaseX, iY, iMode, iId, s_rgActive[iMode - 1], idx);
				s_iLastLoggedMode = iMode;
			}
		}
	}

	// Kein separater g_bar/g_slider: der Balken mit Knopf steckt bereits in den
	// *Act-Sprites (gausshud2/gausshud4) am unteren Rand der Label-Spalte.
	// Retail FUN_10026440 zeichnet ausschliesslich die vier Label-Sprites.
}

//=========================================================
// Naeherung (nicht Retail-belegt, siehe findings/client/hud_gap_2026-11-01.md, Schritt 10):
// Retail sucht das Ziel im Client (FUN_10013540) und zeichnet das Zielvisier-Sprite an dessen Bildposition.
// Hier: nächstes Studio-Modell im Blickkegel von 10 Grad, Abstand max. 8192; Sprite "autoaim" der
// aktuellen Waffe an der Bildposition des Ziels. Die Winkelkorrektur der Engine bleibt unveraendert.
// Kegelwinkel und Auswahl sind Annahmen dieser Umsetzung.
//=========================================================
void CHudAmmo::DrawAutoaimTarget()
{
	if (!m_pWeapon || 0 == m_pWeapon->hAutoaim)
		return;

	cl_entity_t* pLocal = gEngfuncs.GetLocalPlayer();
	if (!pLocal)
		return;

	float viewAngles[3];
	gEngfuncs.GetViewAngles(viewAngles);
	float fwd[3], rgt[3], upv[3];
	AngleVectors(viewAngles, fwd, rgt, upv);
	const Vector vecForward(fwd[0], fwd[1], fwd[2]);

	const Vector vecEye(pLocal->origin[0], pLocal->origin[1], pLocal->origin[2]);
	const float flCosCone = 0.9848f; // cos(10 Grad)
	float flBest = -1.0f;
	cl_entity_t* pBest = nullptr;
	Vector vecBestOrigin;

	for (int i = 1; i < 512; i++)
	{
		cl_entity_t* pEnt = gEngfuncs.GetEntityByIndex(i);
		if (!pEnt || pEnt == pLocal || !pEnt->model || pEnt->model->type != mod_studio)
			continue;

		const Vector vecOrigin(pEnt->origin[0], pEnt->origin[1], pEnt->origin[2]);
		Vector vecTo = vecOrigin - vecEye;
		const float flDist = vecTo.Length();
		if (flDist < 1.0f || flDist > 8192.0f)
			continue;
		const float flDot = DotProduct(vecTo.Normalize(), vecForward);
		if (flDot < flCosCone)
			continue;
		if (flDot > flBest)
		{
			flBest = flDot;
			pBest = pEnt;
			vecBestOrigin = vecOrigin;
		}
	}

	if (!pBest)
		return;

	float screen[3];
	const float flWorld[3] = {vecBestOrigin.x, vecBestOrigin.y, vecBestOrigin.z};
	if (0 != gEngfuncs.pTriAPI->WorldToScreen(const_cast<float*>(flWorld), screen))
		return;

	const int x = (int)((screen[0] + 1.0f) * 0.5f * ScreenWidth);
	const int y = (int)((1.0f - screen[1]) * 0.5f * ScreenHeight);
	const Rect& rc = m_pWeapon->rcAutoaim;
	const int w = rc.right - rc.left;
	const int h = rc.bottom - rc.top;

	SPR_Set(m_pWeapon->hAutoaim, 255, 255, 255);
	SPR_DrawHoles(0, x - w / 2, y - h / 2, &rc);
}
