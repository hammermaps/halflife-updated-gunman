//=========================================================
// CHudTemperature - siehe temperature.h.
// Umsetzung nach Retail-Dekompilat:
//  - Nachricht TempX: Waffen-ID und Hitze; gespeichert nur, wenn die Waffe der aktuellen Waffe entspricht und die Hitze > 0 ist.
//  - Anzahl Balken = (int)(Hitze * 1,16) (Konstante 0x10061430). Balken i: Breite 1, Hoehe 18, Farbe r = 255*i/58 (max. 255),
//    g = 255 (bei r > 254 fallend: (0x39c6 - 255*i)/58 + 240), ab Hitze 99: r = 255, g = 0.
//  - Warntexte: 51..75 "Warning", 76..98 "Danger", ab 99 "MALFUNCTION" (Textdateien text/warning.txt, danger.txt, malfunction.txt).
//  - Dial-Sprite "temperature" (Sprite-Liste hud.txt, Gruppe dials) auf Panel-Position (0, 25).
// Textfarben folgen den im Retail-Konstruktor benannten Schemes "Temp Text" und "Temp Danger"
// aus den Aufloesungs-Textschemes. TextPanel-Positionen (x=20/25/0, y=0) stammen aus dem Konstruktor.
// Warnton "weapons/overheat.wav" wird hier nicht abgespielt (Ausloeser nicht belegt).
//=========================================================
#include "hud.h"
#include "cl_util.h"
#include "temperature.h"
#include "ammo.h"
#include "parsemsg.h"

DECLARE_MESSAGE(m_Temperature, TempX)

// Retail-Konstanten (Dekompilat): Panel-Position relativ zur Bildschirmmitte/-unterkante.
#define TEMP_PANEL_HALF_W 64 // 0x40
#define TEMP_PANEL_BOTTOM 65 // 0x41 vom unteren Rand
#define TEMP_BAR_OFFSET_X 54 // 0x36
#define TEMP_BAR_OFFSET_Y 33 // 0x21 vom unteren Rand
#define TEMP_BAR_HEIGHT 18   // 0x12

bool CHudTemperature::Init()
{
	HOOK_MESSAGE(TempX);
	gEngfuncs.pfnRegisterVariable("gm_test_temp", "0", FCVAR_ARCHIVE); // Testhilfe (Hitze erzwingen)
	m_iFlags = 0;
	gHUD.AddHudElem(this);
	return true;
}

bool CHudTemperature::VidInit()
{
	m_HUD_temperature = gHUD.GetSpriteIndex("temperature");
	m_iFlags |= HUD_ACTIVE;
	return true;
}

bool CHudTemperature::MsgFunc_TempX(const char* pszName, int iSize, void* pbuf)
{
	BEGIN_READ(pbuf, iSize);
	const int iWeaponId = READ_BYTE();
	const int iHeat = READ_BYTE();

	// Retail (FUN_10023810): Hitze nur bei passender aktueller Waffe und Hitze > 0 uebernehmen.
	WEAPON* pWeapon = gHUD.m_Ammo.GetCurrentWeapon();
	gEngfuncs.Con_Printf("[test] TempX recv id=%d heat=%d curId=%d\n", iWeaponId, iHeat, pWeapon ? pWeapon->iId : -1);
	if (pWeapon && iHeat > 0 && pWeapon->iId == iWeaponId)
	{
		m_iWeaponId = iWeaponId;
		m_iHeat = iHeat;
	}
	return true;
}

bool CHudTemperature::Draw(float flTime)
{
	// Testhilfe: `gm_test_temp <0..100>` erzwingt einen Hitze-Wert fuer
	// Bildbelege (0 = aus). Ohne Cvar bleibt das Retail-Verhalten.
	static cvar_t* s_pcvTestTemp = nullptr;
	if (!s_pcvTestTemp)
		s_pcvTestTemp = gEngfuncs.pfnGetCvarPointer("gm_test_temp");
	if (s_pcvTestTemp && s_pcvTestTemp->value > 0.0f)
	{
		m_iHeat = (int)s_pcvTestTemp->value;
		if (m_iWeaponId == 0)
		{
			WEAPON* pW = gHUD.m_Ammo.GetCurrentWeapon();
			if (pW)
				m_iWeaponId = pW->iId;
		}
	}

	// Retail (FUN_10029f30): ohne Waffe oder bei fremder Waffe nichts zeigen.
	WEAPON* pWeapon = gHUD.m_Ammo.GetCurrentWeapon();
	if (!pWeapon || pWeapon->iId != m_iWeaponId)
		return true;

	{
		static int s_last = -1;
		if (s_last != m_iHeat)
		{
			s_last = m_iHeat;
			gEngfuncs.Con_Printf("[test] temp draw heat=%d x0=%d y0=%d dialIdx=%d\n", m_iHeat, ScreenWidth / 2 - TEMP_BAR_OFFSET_X, ScreenHeight - TEMP_BAR_OFFSET_Y, m_HUD_temperature);
		}
	}

	const int x0 = ScreenWidth / 2 - TEMP_BAR_OFFSET_X;
	const int y0 = ScreenHeight - TEMP_BAR_OFFSET_Y;
	const int px = ScreenWidth / 2 - TEMP_PANEL_HALF_W;
	const int py = ScreenHeight - TEMP_PANEL_BOTTOM;

	// Rahmen/Beschriftung zuerst (Sprite "temperature", Panel-Position 0,25).
	if (m_HUD_temperature >= 0)
	{
		SPR_Set(gHUD.GetSprite(m_HUD_temperature), 255, 255, 255);
		SPR_DrawHoles(0, px, py + 25, &gHUD.GetSpriteRect(m_HUD_temperature));
	}

	// Fuellung als Sprite-Overlay "g_bar" (160x24) in der Skalenleiste der
	// Zelle "temperature": das Band liegt 17..21 px unter der Zelloberkante.
	// Vorher wurde ein FillRGBA-Rechteck ueber die Beschriftung gelegt — der
	// Balken sass dadurch nicht in der Skala (Nutzerbefund 2026-11-21).
	const int iBarIdx = gHUD.GetSpriteIndex("g_bar");
	if (iBarIdx >= 0 && m_iHeat > 0)
	{
		Rect rcBar = gHUD.GetSpriteRect(iBarIdx);
		Rect r = rcBar;
		// Senkrecht mittig in der Skala (Zelle 0..31, Mitte 16): Balken ueber
		// die mittleren 10 Zeilen, nicht nur in der oberen Rille.
		r.top = rcBar.top + 8;
		r.bottom = rcBar.top + 18;
		// Nur so viele Quellpixel wie die Skala breit ist (56 px), sonst
		// laeuft der 160-px-Balken rechts aus der Anzeige heraus.
		r.right = rcBar.left + (int)(56.0f * V_min(100, m_iHeat) / 100.0f);

		int fr = 0, fg = 255, fb = 0;
		if (m_iHeat >= 76)
		{
			fr = 255;
			fg = 32;
		}
		else if (m_iHeat >= 51)
		{
			fr = 255;
			fg = 200;
		}

		SPR_Set(gHUD.GetSprite(iBarIdx), fr, fg, fb);
		SPR_DrawAdditive(0, px + 5, py + 25 + 11, &r);
	}

	// Warntexte nach Hitzestufe (nur eine Stufe gleichzeitig).
	if (m_iHeat >= 51 && m_iHeat < 76)
		gHUD.DrawHudString(px + 20, py, ScreenWidth, "Warning", 255, 255, 0);
	else if (m_iHeat >= 76 && m_iHeat < 99)
		gHUD.DrawHudString(px + 25, py, ScreenWidth, "Danger", 255, 10, 10);
	else if (m_iHeat >= 99)
		gHUD.DrawHudString(px, py, ScreenWidth, "MALFUNCTION", 255, 10, 10);

	return true;
}
