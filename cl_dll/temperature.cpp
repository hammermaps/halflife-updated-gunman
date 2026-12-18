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
	// Aus der 128x32-TGA gfx/vgui/640_temperature.tga erzeugter Sprite
	// (transparenter Innenraum, Rahmen + TEMPERATURE-Beschriftung).
	m_HUD_temperature = gHUD.GetSpriteIndex("temperature_panel");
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
	(void)x0; (void)y0;
	const int px = ScreenWidth / 2 - TEMP_PANEL_HALF_W;
	// Retail 02-07-25: 128x32-Panel "temperature_panel" (aus der VGUI-TGA)
	// mittig, 14 px vom unteren Rand (Zelloberkante = H-46). Innenraum
	// (x 11..117, y 7..24) ist transparent; die Farbe wird davor gezeichnet
	// und scheint durch. Fruehere Naeherung mit dials.spr + g_bar zeigte
	// stattdessen eine weisse Skala mit darueberliegendem Balken.
	const int py = ScreenHeight - 46;

	if (m_HUD_temperature >= 0 && m_iHeat > 0)
	{
		int fr = 0, fg = 255, fb = 0;
		if (m_iHeat >= 76)
		{
			fr = 255;
			fg = 32;
			fb = 0;
		}
		else if (m_iHeat >= 51)
		{
			fr = 255;
			fg = 200;
			fb = 0;
		}

		const int iFillW = (107 * V_min(100, m_iHeat)) / 100;
		FillRGBA(px + 11, py + 7, iFillW, 18, fr, fg, fb, 255);
		SPR_Set(gHUD.GetSprite(m_HUD_temperature), 255, 255, 255);
		SPR_DrawAdditive(0, px, py, &gHUD.GetSpriteRect(m_HUD_temperature));
	}

	// Warntexte nach Hitzestufe (nur eine Stufe gleichzeitig), oberhalb des
	// Panels statt hineinragend.
	const int iWarnY = py - gHUD.m_iFontHeight - 2;
	if (m_iHeat >= 51 && m_iHeat < 76)
		gHUD.DrawHudString(px + 20, iWarnY, ScreenWidth, "Warning", 255, 255, 0);
	else if (m_iHeat >= 76 && m_iHeat < 99)
		gHUD.DrawHudString(px + 25, iWarnY, ScreenWidth, "Danger", 255, 10, 10);
	else if (m_iHeat >= 99)
		gHUD.DrawHudString(px, iWarnY, ScreenWidth, "MALFUNCTION", 255, 10, 10);

	return true;
}
