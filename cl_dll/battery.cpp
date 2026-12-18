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
// battery.cpp
//
// implementation of CHudBattery class
//

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"

#include <string.h>
#include <stdio.h>

DECLARE_MESSAGE(m_Battery, Battery)

bool CHudBattery::Init()
{
	m_iBat = 0;
	m_fFade = 0;
	m_iFlags = 0;
	m_pCvarSmallHud = gEngfuncs.pfnGetCvarPointer("hud_smallhud");

	HOOK_MESSAGE(Battery);

	gHUD.AddHudElem(this);

	return true;
}


bool CHudBattery::VidInit()
{
	int HUD_suit_empty = gHUD.GetSpriteIndex("suit_empty");
	int HUD_suit_full = gHUD.GetSpriteIndex("suit_full");

	m_hSprite1 = m_hSprite2 = 0; // delaying get sprite handles until we know the sprites are loaded
	m_prc1 = &gHUD.GetSpriteRect(HUD_suit_empty);
	m_prc2 = &gHUD.GetSpriteRect(HUD_suit_full);
	m_iHeight = m_prc2->bottom - m_prc1->top;
	m_fFade = 0;
	m_HUD_armor_graph = gHUD.GetSpriteIndex("armor_graph");
	return true;
}

bool CHudBattery::MsgFunc_Battery(const char* pszName, int iSize, void* pbuf)
{
	m_iFlags |= HUD_ACTIVE;

	BEGIN_READ(pbuf, iSize);
	int x = READ_SHORT();

	if (x != m_iBat)
	{
		m_fFade = FADE_TIME;
		m_iBat = x;
	}

	return true;
}


bool CHudBattery::Draw(float flTime)
{
	if ((gHUD.m_iHideHUDDisplay & HIDEHUD_HEALTH) != 0)
		return true;
	if (gHUD.m_Tank.IsActive())
		return true;

	// Retail client.dll CHudBattery::Draw (0x10027180-0x10027304) zeichnet
	// KEINE suit_empty/suit_full-Grafik: links im Blechpanel sitzt der
	// armor_graph-Balken (x=27, y=Bildschirmhoehe-112), die Zahl steht in
	// Gruen (0,255,0) direkt unter der Health-Zahl (x=164 gross / 35 klein,
	// y=Bildschirmhoehe-63). Vorbild ist der Dekompilat-Ablauf:
	//   Balken: rect.top bleibt, rect.bottom = clamp(armor, 1, 96)
	//   Zahl:   DrawHudNumber(x, y, DHN_3DIGITS|DHN_DRAWZERO, armor, 0,255,0)
	// Eine Suit-Bedingung kennt Retail hier nicht (nachgewiesen im
	// Dekompilat: der Zweig beginnt direkt mit HIDEHUD_HEALTH).

	int r = 0, g = 255, b = 0;
	int a;

	// Fade wie im SDK-Stock (nur Helligkeit des Zahlenwerts)
	if (0 != m_fFade)
	{
		if (m_fFade > FADE_TIME)
			m_fFade = FADE_TIME;

		m_fFade -= (gHUD.m_flTimeDelta * 20);
		if (m_fFade <= 0)
		{
			a = 128;
			m_fFade = 0;
		}

		a = MIN_ALPHA + (m_fFade / FADE_TIME) * 128;
	}
	else
		a = MIN_ALPHA;

	ScaleColors(r, g, b, a);

	bool bLargeHud = ScreenWidth >= 641 && (m_pCvarSmallHud == nullptr || m_pCvarSmallHud->value == 0);
	// Die Zahl gehoert in das untere Kaestchen des Panels und rechtsbuendig
	// unter die Health-Zahl. Der "100"-Sprite der Health endet bei x=201
	// (x=161, Breite 40). DrawHudNumber setzt bei 3 Ziffern die Einerstelle
	// auf x + 2*Ziffernbreite; damit die Zahl rechts bei 201 endet, wird x um
	// die Gesamtbreite (3 Ziffern) zurueckgerechnet. Fuer Armor 0 landete die
	// Ziffer vorher bei x=208 (ausserhalb des Kaestchens).
	const int iDigitWidth = gHUD.GetSpriteRect(gHUD.GetSpriteIndex("number_0")).right - gHUD.GetSpriteRect(gHUD.GetSpriteIndex("number_0")).left;
	// Rechte Kante wie die Health-Zahl: grosses HUD endet der "100"-Sprite
	// bei x=161 Breite 40 -> 201; kleines HUD endet bei 35 + 3 Ziffern.
	const int iRightEdge = (bLargeHud ? (161 + 40) : (35 + 3 * iDigitWidth)) + 1; // 2 px zurueck nach links (Nutzerkorrektur)
	const int x = iRightEdge - gHUD.GetHudNumberWidth(V_min(100, m_iBat), 3, DHN_3DIGITS);
	const int y = ScreenHeight - 54; // 1 px tiefer (Nutzerkorrektur)

	// Zahl 0..100 — gleiche Schrift/Groesse wie die Health-Zahl: ueber 99
	// dasselbe "number_10"-Sprite (Vorgabe Health), sonst die normalen
	// Ziffern. Farbe bleibt Gruen.
	const int iArmor = V_min(100, m_iBat);
	// 100: eigener Sprite "number_10" (42x32) — drei Grossziffern waeren
	// 54 px breit und passen nicht in das Kaestchen (Nutzerbefund).
	const int iNum10 = gHUD.GetSpriteIndex("number_10");
	if (iArmor > 99 && iNum10 >= 0 && bLargeHud)
	{
		const Rect& rc10 = gHUD.GetSpriteRect(iNum10);
		SPR_Set(gHUD.GetSprite(iNum10), r, g, b);
		SPR_DrawAdditive(0, iRightEdge - (rc10.right - rc10.left), ScreenHeight - 64, &rc10);
	}
	else
	{
		// Ziffern in Health-Groesse (32 px, Sprite "numbers"), rechtsbuendig
		// an derselben Kante. Die kleinen 20x24-Ziffern wirkten neben der
		// Health-Zahl zu klein (Nutzerbefund 2026-11-21).
		const int iBigW = 18;
		const int iBigY = ScreenHeight - 64; // 1 px tiefer (Nutzerkorrektur)
		char szNum[8];
		snprintf(szNum, sizeof(szNum), "%d", iArmor);
		const int iLen = (int)strlen(szNum);
		int xd = iRightEdge - iLen * iBigW;
		bool bBigOk = bLargeHud;
		for (int i = 0; i < iLen && bBigOk; ++i)
		{
			char szName[24];
			snprintf(szName, sizeof(szName), "number_big_%d", szNum[i] - '0');
			if (gHUD.GetSpriteIndex(szName) < 0)
				bBigOk = false;
		}

		if (bBigOk)
		{
			for (int i = 0; i < iLen; ++i)
			{
				char szName[24];
				snprintf(szName, sizeof(szName), "number_big_%d", szNum[i] - '0');
				const int idx = gHUD.GetSpriteIndex(szName);
				SPR_Set(gHUD.GetSprite(idx), r, g, b);
				SPR_DrawAdditive(0, xd + i * iBigW, iBigY, &gHUD.GetSpriteRect(idx));
			}
		}
		else
			gHUD.DrawHudNumber(x, y, DHN_3DIGITS | DHN_DRAWZERO, iArmor, r, g, b);
	}

	return true;
}

void CHudBattery::DrawArmorBar(bool bLargeHud)
{
	(void)bLargeHud;
	// Balken im Gehaeuse oben links. Retail (0x10027180-0x10027304, siehe
	// findings/client/hud_abgleich_2026-11-05.md): armor_graph (hud.txt,
	// Rect 0,0,96,25) liegt bei (27, ScreenHeight-112); Retail kuerzt das
	// Rechteckfeld an +0x0c, in HL1-wrect_t ({left,right,top,bottom}) ist das
	// der rechte Rand: right = clamp(armor, 1, 96).
	//
	// Frueher lag der Balken auf Nutzerwunsch unter der Health-Zahl
	// (y = ScreenHeight-58). Dort lief er quer durch die Armor-Ziffern und
	// ueber den Panelrand hinaus (Screenshot out/run/hud_custom640) — deshalb
	// zurueck auf die Retail-Position.
	if (m_HUD_armor_graph >= 0)
	{
		Rect rc = gHUD.GetSpriteRect(m_HUD_armor_graph);
		const int iFullWidth = rc.right - rc.left;
		const int iArmor = V_min(100, V_max(0, m_iBat));

		// Retail: right = clamp(armor, 1, 96) — mindestens ein Pixel.
		const int iWidth = V_max(1, (iFullWidth * iArmor) / 100);
		rc.right = rc.left + iWidth;

		SPR_Set(gHUD.GetSprite(m_HUD_armor_graph), 255, 255, 255);
		SPR_DrawAdditive(0, 27, ScreenHeight - 112, &rc);
	}
}
