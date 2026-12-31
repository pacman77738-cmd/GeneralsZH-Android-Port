/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// GeneralsX @feature Android port 13/11/2026 The single-player cheat menu, opened by the Cheats button
// of the in-game Options (OptionsMenu.cpp), which exists only in a game against the computer
// (GXSinglePlayerCheat::menuAvailable). Each button sends MSG_GX_SINGLE_PLAYER_CHEAT; the game logic
// applies it (GameLogicDispatch.cpp). The popup is built here rather than from a .wnd, in the look of
// the Options screen beneath it (GXWindowLook), as the Extras popup is.
// GeneralsX @feature trainer Expanded to a 2-column trainer menu with all 16 single-player cheats.

#include "PreRTS.h"
#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Registry.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GXWindowLook.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GXSinglePlayerCheat.h"
#include <cstdlib>
#include <cstring>

namespace
{
	// Indices:
	//  0 Title, 1 +10k, 2 InstBuild ON, 3 InstBuild OFF, 4 Reveal map, 5 +1 Gen pt, 6 Close, 7 Options btn,
	//  8 +50k, 9 FreeBuild ON, 10 FreeBuild OFF, 11 NoPrereqs ON, 12 NoPrereqs OFF,
	// 13 UnlimPower ON, 14 UnlimPower OFF, 15 GodMode ON, 16 GodMode OFF, 17 NoCooldown ON, 18 NoCooldown OFF,
	// 19 Heal all, 20 Max veterancy, 21 Kill selected, 22 Unlock all sciences, 23 +5 Gen pts, 24 Kill all enemies.
	struct CheatTexts { const char *language; const wchar_t *text[25]; };
	const CheatTexts kCheatTexts[] = {
		{ "english", {
			L"CHEATS", L"+10000 money", L"Instant build: ON", L"Instant build: OFF", L"Reveal map", L"+1 General's point", L"Close", L"Cheats",
			L"+50000 money", L"Free build: ON", L"Free build: OFF", L"Ignore tech: ON", L"Ignore tech: OFF",
			L"Unlim. power: ON", L"Unlim. power: OFF", L"God mode: ON", L"God mode: OFF", L"No cooldown: ON", L"No cooldown: OFF",
			L"Heal all units", L"Max veterancy", L"Kill selected", L"Unlock all sciences", L"+5 General's pts", L"Kill all enemies"
		} },
		{ "russian", {
			L"ЧИТЫ", L"+10000 денег", L"Мгнов. постр.: ВКЛ", L"Мгнов. постр.: ВЫКЛ", L"Открыть карту", L"+1 очко генерала", L"Закрыть", L"Читы",
			L"+50000 денег", L"Бесплатно: ВКЛ", L"Бесплатно: ВЫКЛ", L"Без требований: ВКЛ", L"Без требований: ВЫКЛ",
			L"Беск. энергия: ВКЛ", L"Беск. энергия: ВЫКЛ", L"Бессмертие: ВКЛ", L"Бессмертие: ВЫКЛ", L"Без отката: ВКЛ", L"Без отката: ВЫКЛ",
			L"Вылечить всех", L"Макс. опыт", L"Убить выбранных", L"Все науки", L"+5 очков генерала", L"Убить всех врагов"
		} },
		{ "ukrainian", {
			L"ЧИТИ", L"+10000 грошей", L"Миттєве буд.: УВІМК", L"Миттєве буд.: ВИМК", L"Відкрити карту", L"+1 очко генерала", L"Закрити", L"Чити",
			L"+50000 грошей", L"Безкоштовно: УВІМК", L"Безкоштовно: ВИМК", L"Без вимог: УВІМК", L"Без вимог: ВИМК",
			L"Неск. енергія: УВІМК", L"Неск. енергія: ВИМК", L"Безсмертя: УВІМК", L"Безсмертя: ВИМК", L"Без паузи: УВІМК", L"Без паузи: ВИМК",
			L"Вилікувати всіх", L"Макс. досвід", L"Вбити обраних", L"Усі науки", L"+5 очок генерала", L"Вбити всіх ворогів"
		} },
		{ "interslavic", {
			L"ČITY", L"+10000 pěnęzej", L"Mom. gradnja: VKL", L"Mom. gradnja: IZKL", L"Odkryti kartu", L"+1 točka generala", L"Zatvoriti", L"Čity",
			L"+50000 pěnęzej", L"Bezplatno: VKL", L"Bezplatno: IZKL", L"Bez uslovij: VKL", L"Bez uslovij: IZKL",
			L"Bezgr. energija: VKL", L"Bezgr. energija: IZKL", L"Bezsmertje: VKL", L"Bezsmertje: IZKL", L"Bez čakanja: VKL", L"Bez čakanja: IZKL",
			L"Izlěčiti vsěh", L"Maks. opyt", L"Ubiti izbranyh", L"Vsě nauki", L"+5 toček generala", L"Ubiti vsěh vragov"
		} },
		{ "german", {
			L"CHEATS", L"+10000 Geld", L"Sofortbau: AN", L"Sofortbau: AUS", L"Karte aufdecken", L"+1 Generalspunkt", L"Schließen", L"Cheats",
			L"+50000 Geld", L"Gratisbau: AN", L"Gratisbau: AUS", L"Ohne Voraus.: AN", L"Ohne Voraus.: AUS",
			L"Unbeg. Strom: AN", L"Unbeg. Strom: AUS", L"Unverwundbar: AN", L"Unverwundbar: AUS", L"Kein Cooldown: AN", L"Kein Cooldown: AUS",
			L"Alle heilen", L"Max. Erfahrung", L"Auswahl zerstören", L"Alle Technologien", L"+5 Generalspunkte", L"Alle Feinde zerst."
		} },
		{ "french", {
			L"TRICHES", L"+10000 crédits", L"Const. inst.: OUI", L"Const. inst.: NON", L"Révéler la carte", L"+1 pt de général", L"Fermer", L"Triches",
			L"+50000 crédits", L"Gratuit: OUI", L"Gratuit: NON", L"Sans préreq.: OUI", L"Sans préreq.: NON",
			L"Énergie inf.: OUI", L"Énergie inf.: NON", L"Invincible: OUI", L"Invincible: NON", L"Sans délai: OUI", L"Sans délai: NON",
			L"Soigner tout", L"Vétéran max", L"Détruire sélection", L"Toutes sciences", L"+5 pts de général", L"Tuer ennemis"
		} },
		{ "spanish", {
			L"TRUCOS", L"+10000 dinero", L"Const. inst.: SÍ", L"Const. inst.: NO", L"Revelar mapa", L"+1 pt de general", L"Cerrar", L"Trucos",
			L"+50000 dinero", L"Gratis: SÍ", L"Gratis: NO", L"Sin requis.: SÍ", L"Sin requis.: NO",
			L"Energía ilim.: SÍ", L"Energía ilim.: NO", L"Modo dios: SÍ", L"Modo dios: NO", L"Sin espera: SÍ", L"Sin espera: NO",
			L"Curar a todos", L"Rango máx.", L"Destruir selec.", L"Todas ciencias", L"+5 pts de general", L"Matar enemigos"
		} },
		{ "brazilian", {
			L"TRAPAÇAS", L"+10000 dinheiro", L"Const. inst.: SIM", L"Const. inst.: NÃO", L"Revelar mapa", L"+1 pt de general", L"Fechar", L"Trapaças",
			L"+50000 dinheiro", L"Grátis: SIM", L"Grátis: NÃO", L"Sem requis.: SIM", L"Sem requis.: NÃO",
			L"Energia ilim.: SIM", L"Energia ilim.: NÃO", L"Invencível: SIM", L"Invencível: NÃO", L"Sem recarga: SIM", L"Sem recarga: NÃO",
			L"Curar todos", L"Veterano máx.", L"Matar selec.", L"Todas ciências", L"+5 pts de general", L"Matar inimigos"
		} },
		{ "polish", {
			L"KODY", L"+10000 pieniędzy", L"Natychm. bud.: WŁ.", L"Natychm. bud.: WYŁ.", L"Odkryj mapę", L"+1 pkt generała", L"Zamknij", L"Kody",
			L"+50000 pieniędzy", L"Za darmo: WŁ.", L"Za darmo: WYŁ.", L"Bez wymagań: WŁ.", L"Bez wymagań: WYŁ.",
			L"Niesk. energia: WŁ.", L"Niesk. energia: WYŁ.", L"Nieśmierteln.: WŁ.", L"Nieśmierteln.: WYŁ.", L"Bez czekania: WŁ.", L"Bez czekania: WYŁ.",
			L"Ulecz wszystkich", L"Maks. doświadczenie", L"Zabij zaznacz.", L"Wszystkie nauki", L"+5 pkt generała", L"Zabij wrogów"
		} },
		{ "chinese", {
			L"作弊", L"+10000 资金", L"瞬间建造：开", L"瞬间建造：关", L"显示全图", L"+1 将军点数", L"关闭", L"作弊",
			L"+50000 资金", L"免费建造：开", L"免费建造：关", L"无视前提：开", L"无视前提：关",
			L"无限电力：开", L"无限电力：关", L"无敌模式：开", L"无敌模式：关", L"无冷却时间：开", L"无冷却时间：关",
			L"治疗全部", L"最高军衔", L"消灭所选", L"解锁全部科技", L"+5 将军点数", L"消灭所有敌人"
		} },
		{ "korean", {
			L"치트", L"+10000 자금", L"즉시 건설: 켜짐", L"즉시 건설: 꺼짐", L"지도 공개", L"+1 장군 포인트", L"닫기", L"치트",
			L"+50000 자금", L"무료 건설: 켜짐", L"무료 건설: 꺼짐", L"선행 무시: 켜짐", L"선행 무시: 꺼짐",
			L"무한 전력: 켜짐", L"무한 전력: 꺼짐", L"무적 모드: 켜짐", L"무적 모드: 꺼짐", L"쿨타임 제거: 켜짐", L"쿨타임 제거: 꺼짐",
			L"전체 회복", L"최고 계급", L"선택 제거", L"모든 기술 해제", L"+5 장군 포인트", L"모든 적 제거"
		} },
		{ "arabic", {
			L"الغش", L"+10000 مال", L"بناء فوري: تشغيل", L"بناء فوري: إيقاف", L"كشف الخريطة", L"+1 نقطة جنرال", L"إغلاق", L"غش",
			L"+50000 مال", L"بناء مجاني: تشغيل", L"بناء مجاني: إيقاف", L"تجاهل الشروط: تشغيل", L"تجاهل الشروط: إيقاف",
			L"طاقة لا نهائية: تشغيل", L"طاقة لا نهائية: إيقاف", L"عدم الموت: تشغيل", L"عدم الموت: إيقاف", L"بلا انتظار: تشغيل", L"بلا انتظار: إيقاف",
			L"شفاء الكل", L"أقصى خبرة", L"تدمير المحدد", L"فتح كل العلوم", L"+5 نقاط جنرال", L"قتل جميع الأعداء"
		} },
		{ "persian", {
			L"تقلب", L"+10000 پول", L"ساخت فوری: روشن", L"ساخت فوری: خاموش", L"نمایش کل نقشه", L"+1 امتیاز ژنرال", L"بستن", L"تقلب",
			L"+50000 پول", L"ساخت رایگان: روشن", L"ساخت رایگان: خاموش", L"بدون پیش‌نیاز: روشن", L"بدون پیش‌نیاز: خاموش",
			L"برق نامحدود: روشن", L"برق نامحدود: خاموش", L"حالت خدا: روشن", L"حالت خدا: خاموش", L"بدون زمان انتظار: روشن", L"بدون زمان انتظار: خاموش",
			L"درمان همه", L"حداکثر درجه", L"نابودی انتخاب‌شده", L"باز کردن همه علوم", L"+5 امتیاز ژنرال", L"نابودی همه دشمنان"
		} },
		{ "indonesian", {
			L"CHEAT", L"+10000 uang", L"Bangun instan: AKTIF", L"Bangun instan: NONAKTIF", L"Buka peta", L"+1 poin Jenderal", L"Tutup", L"Cheat",
			L"+50000 uang", L"Gratis bangun: AKTIF", L"Gratis bangun: NONAKTIF", L"Abaikan syarat: AKTIF", L"Abaikan syarat: NONAKTIF",
			L"Listrik penuh: AKTIF", L"Listrik penuh: NONAKTIF", L"Kebal: AKTIF", L"Kebal: NONAKTIF", L"Tanpa jeda: AKTIF", L"Tanpa jeda: NONAKTIF",
			L"Pulihkan semua", L"Rank maksimal", L"Hancurkan pilihan", L"Buka semua ilmu", L"+5 poin Jenderal", L"Basmi semua musuh"
		} },
	};

	const CheatTexts &cheatTexts()
	{
		const char *pack = getenv("GENERALSX_TEXT_LANGUAGE");
		AsciiString language = (pack != nullptr && pack[0] != '\0') ? AsciiString(pack) : GetRegistryLanguage();
		language.toLower();
		for (Int i = 0; i < (Int)(sizeof(kCheatTexts) / sizeof(kCheatTexts[0])); ++i)
			if (language.compare(kCheatTexts[i].language) == 0)
				return kCheatTexts[i];
		return kCheatTexts[0];
	}

	// Visual grid order (8 rows x 2 columns) mapped to GXSinglePlayerCheat::Cheat IDs.
	const Int kGridOrder[GXSinglePlayerCheat::COUNT] = {
		GXSinglePlayerCheat::ADD_CASH,               GXSinglePlayerCheat::ADD_CASH_50K,
		GXSinglePlayerCheat::TOGGLE_INSTANT_BUILD,   GXSinglePlayerCheat::TOGGLE_FREE_BUILD,
		GXSinglePlayerCheat::TOGGLE_IGNORE_PREREQS,  GXSinglePlayerCheat::TOGGLE_UNLIMITED_POWER,
		GXSinglePlayerCheat::TOGGLE_GOD_MODE,        GXSinglePlayerCheat::TOGGLE_NO_COOLDOWN,
		GXSinglePlayerCheat::HEAL_ALL_UNITS,         GXSinglePlayerCheat::MAX_VETERANCY_SELECTED,
		GXSinglePlayerCheat::KILL_SELECTED,          GXSinglePlayerCheat::UNLOCK_ALL_SCIENCES,
		GXSinglePlayerCheat::ADD_GENERAL_POINT,      GXSinglePlayerCheat::ADD_GENERAL_POINTS_5,
		GXSinglePlayerCheat::REVEAL_MAP,             GXSinglePlayerCheat::KILL_ALL_ENEMIES,
	};

	const Int kButtons = GXSinglePlayerCheat::COUNT + 1; // the cheats and Close
	GameWindow *s_popup = nullptr;
	GameWindow *s_hiddenOptions = nullptr;
	GameWindow *s_buttons[kButtons] = {};
	IRegion2D s_panel = { { 0, 0 }, { 0, 0 } };
	Color s_dim = GameMakeColor(0, 0, 0, 160);
	WinDrawData s_frame = { nullptr, GameMakeColor(0, 0, 0, 255), GameMakeColor(255, 190, 1, 255) };
	// Track toggle flips sent while paused under Options until the logic frame advances.
	Int s_pendingMask = 0;
	UnsignedInt s_pendingFrame = 0;

	Int effectiveToggleMask()
	{
		Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		Int mask = GXSinglePlayerCheat::currentToggleMask(player);
		if (TheGameLogic && TheGameLogic->getFrame() == s_pendingFrame)
			mask ^= s_pendingMask;
		return mask;
	}

	const wchar_t *labelForCheat(const CheatTexts &t, Int cheat, Int mask)
	{
		switch (cheat)
		{
			case GXSinglePlayerCheat::ADD_CASH:               return t.text[1];
			case GXSinglePlayerCheat::TOGGLE_INSTANT_BUILD:   return (mask & GXSinglePlayerCheat::MASK_INSTANT_BUILD)   ? t.text[2]  : t.text[3];
			case GXSinglePlayerCheat::REVEAL_MAP:             return t.text[4];
			case GXSinglePlayerCheat::ADD_GENERAL_POINT:      return t.text[5];
			case GXSinglePlayerCheat::ADD_CASH_50K:           return t.text[8];
			case GXSinglePlayerCheat::TOGGLE_FREE_BUILD:      return (mask & GXSinglePlayerCheat::MASK_FREE_BUILD)      ? t.text[9]  : t.text[10];
			case GXSinglePlayerCheat::TOGGLE_IGNORE_PREREQS:  return (mask & GXSinglePlayerCheat::MASK_IGNORE_PREREQS)  ? t.text[11] : t.text[12];
			case GXSinglePlayerCheat::TOGGLE_UNLIMITED_POWER: return (mask & GXSinglePlayerCheat::MASK_UNLIMITED_POWER) ? t.text[13] : t.text[14];
			case GXSinglePlayerCheat::TOGGLE_GOD_MODE:        return (mask & GXSinglePlayerCheat::MASK_GOD_MODE)        ? t.text[15] : t.text[16];
			case GXSinglePlayerCheat::TOGGLE_NO_COOLDOWN:     return (mask & GXSinglePlayerCheat::MASK_NO_COOLDOWN)     ? t.text[17] : t.text[18];
			case GXSinglePlayerCheat::HEAL_ALL_UNITS:         return t.text[19];
			case GXSinglePlayerCheat::MAX_VETERANCY_SELECTED: return t.text[20];
			case GXSinglePlayerCheat::KILL_SELECTED:          return t.text[21];
			case GXSinglePlayerCheat::UNLOCK_ALL_SCIENCES:    return t.text[22];
			case GXSinglePlayerCheat::ADD_GENERAL_POINTS_5:   return t.text[23];
			case GXSinglePlayerCheat::KILL_ALL_ENEMIES:       return t.text[24];
			case GXSinglePlayerCheat::COUNT:                  return t.text[6];
			default:                                          return L"";
		}
	}

	void refreshToggleLabels()
	{
		const CheatTexts &t = cheatTexts();
		const Int mask = effectiveToggleMask();
		for (Int i = 0; i < GXSinglePlayerCheat::COUNT; ++i)
		{
			if (GXSinglePlayerCheat::toggleBitForCheat(i) != 0 && s_buttons[i])
				GadgetButtonSetText(s_buttons[i], UnicodeString(labelForCheat(t, i, mask)));
		}
	}

	void popupDraw(GameWindow *, WinInstanceData *)
	{
		if (!TheDisplay)
			return;
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), s_dim);
		const Int x0 = s_panel.lo.x, y0 = s_panel.lo.y;
		const Int w = s_panel.hi.x - x0, h = s_panel.hi.y - y0;
		if (s_frame.image)
			TheDisplay->drawImage(s_frame.image, x0, y0, x0 + w, y0 + h);
		else if (((s_frame.color >> 24) & 0xFF) != 0)
			TheDisplay->drawFillRect(x0, y0, w, h, s_frame.color);
		TheDisplay->drawOpenRect(x0, y0, w, h, 1.0f, s_frame.borderColor);
	}

	void sendCheat(Int cheat)
	{
		if (!GXSinglePlayerCheat::menuAvailable() || !TheMessageStream)
			return;
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_GX_SINGLE_PLAYER_CHEAT);
		msg->appendIntegerArgument(cheat);
		const Int toggleBit = GXSinglePlayerCheat::toggleBitForCheat(cheat);
		if (toggleBit != 0)
		{
			const UnsignedInt frame = TheGameLogic->getFrame();
			if (frame != s_pendingFrame)
			{
				s_pendingFrame = frame;
				s_pendingMask = 0;
			}
			s_pendingMask ^= toggleBit;
			refreshToggleLabels();
		}
		const CheatTexts &t = cheatTexts();
		const wchar_t *said = labelForCheat(t, cheat, effectiveToggleMask());
		if (TheInGameUI)
			TheInGameUI->messageNoFormat(UnicodeString(said));
		fprintf(stderr, "[GX-CHEAT] menu sent cheat %d\n", cheat);
	}

	WindowMsgHandledType popupSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
	{
		switch (msg)
		{
			case GWM_INPUT_FOCUS:
				if (mData1 == TRUE)
					*(Bool *)mData2 = TRUE;
				return MSG_HANDLED;
			case GBM_SELECTED:
			{
				GameWindow *control = (GameWindow *)mData1;
				for (Int i = 0; i < kButtons; ++i)
				{
					if (control != s_buttons[i])
						continue;
					if (i == GXSinglePlayerCheat::COUNT)
						CloseCheatMenu();
					else
						sendCheat(i);
					return MSG_HANDLED;
				}
				break;
			}
			default:
				break;
		}
		return MSG_IGNORED;
	}
}

UnicodeString CheatMenuButtonLabel()
{
	return UnicodeString(cheatTexts().text[7]);
}

Bool CheatMenuAvailable()
{
	return GXSinglePlayerCheat::menuAvailable();
}

void CloseCheatMenu()
{
	if (!s_popup)
		return;
	GameWindow *popup = s_popup;
	s_popup = nullptr;
	TheWindowManager->winUnsetModal(popup);
	TheWindowManager->winDestroy(popup);
	for (Int i = 0; i < kButtons; ++i)
		s_buttons[i] = nullptr;
	if (s_hiddenOptions)
	{
		s_hiddenOptions->winHide(FALSE);
		s_hiddenOptions = nullptr;
	}
	if (GameWindow *options = GXWindowLook::byName("OptionsMenu.wnd:OptionsMenuParent"))
		TheWindowManager->winSetFocus(options);
}

void OpenCheatMenu()
{
	if (s_popup || !TheWindowManager || !TheDisplay || !CheatMenuAvailable())
		return;
	const Int width = TheDisplay->getWidth(), height = TheDisplay->getHeight();

	// The look of the Options screen: its dimming, a section box, its Accept button and title.
	if (GameWindow *options = GXWindowLook::optionsRoot())
		s_dim = options->winGetInstanceData()->m_enabledDrawData[0].color;
	GameWindow *frame = GXWindowLook::exemplar("OptionsMenu.wnd:VideoParent", 0);
	if (!frame)
		frame = GXWindowLook::exemplar("OptionsMenu.wnd:AudioParent", 0);
	if (frame)
		s_frame = frame->winGetInstanceData()->m_enabledDrawData[0];
	GameWindow *buttonLook = GXWindowLook::exemplar("OptionsMenu.wnd:ButtonAccept", GWS_PUSH_BUTTON);
	GameWindow *titleLook = GXWindowLook::byLabel(GXWindowLook::optionsRoot(), "GUI:Options");

	WinInstanceData inst;
	inst.init();
	inst.m_style = GWS_USER_WINDOW;
	s_popup = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED, 0, 0, width, height, popupSystem, &inst);
	if (!s_popup)
		return;
	s_popup->winSetDrawFunc(popupDraw);

	// Two columns in the middle of the screen: title, 8 rows of cheats, gap, centered Close button.
	const Int cols = 2;
	const Int cheatRows = (GXSinglePlayerCheat::COUNT + cols - 1) / cols;
	const Int rowH = height * 30 / 600, gap = height * 8 / 600, margin = height * 14 / 600;
	const Int colW = width * 280 / 800, colGap = width * 16 / 800;
	const Int totalW = cols * colW + (cols - 1) * colGap;
	const Int totalRows = 1 + cheatRows + 1;
	const Int panelH = margin * 2 + totalRows * rowH + (totalRows - 1) * gap + gap;
	const Int x0 = (width - totalW) / 2, y0 = (height - panelH) / 2;
	s_panel.lo.x = x0 - margin; s_panel.lo.y = y0;
	s_panel.hi.x = x0 + totalW + margin; s_panel.hi.y = y0 + panelH;
	const CheatTexts &t = cheatTexts();
	const Int mask = effectiveToggleMask();
	GameFont *font = buttonLook ? buttonLook->winGetFont() : nullptr;

	Int y = y0 + margin;
	{
		WinInstanceData titleInst;
		TextData textData;
		titleInst.init();
		memset(&textData, 0, sizeof(textData));
		textData.centered = TRUE;
		textData.centeredVertically = TRUE;
		titleInst.m_style = GWS_STATIC_TEXT;
		GameWindow *title = TheWindowManager->gogoGadgetStaticText(s_popup, WIN_STATUS_ENABLED, x0, y, totalW, rowH,
			&titleInst, &textData, font, FALSE);
		if (title)
		{
			GXWindowLook::copy(title, titleLook, FALSE);
			GXWindowLook::copyFont(title, titleLook);
			GadgetStaticTextSetText(title, UnicodeString(t.text[0]));
		}
	}
	y += rowH + gap;
	for (Int slot = 0; slot < GXSinglePlayerCheat::COUNT; ++slot)
	{
		const Int cheat = kGridOrder[slot];
		const Int row = slot / cols;
		const Int col = slot % cols;
		const Int bx = x0 + col * (colW + colGap);
		const Int by = y + row * (rowH + gap);
		WinInstanceData buttonInst;
		buttonInst.init();
		buttonInst.m_style = GWS_PUSH_BUTTON | GWS_MOUSE_TRACK;
		GameWindow *button = TheWindowManager->gogoGadgetPushButton(s_popup, WIN_STATUS_ENABLED, bx, by, colW, rowH,
			&buttonInst, font, FALSE);
		if (button)
		{
			GXWindowLook::copy(button, buttonLook, TRUE);
			GadgetButtonSetText(button, UnicodeString(labelForCheat(t, cheat, mask)));
		}
		s_buttons[cheat] = button;
	}
	y += cheatRows * (rowH + gap) + gap;
	{
		const Int closeX = x0 + (totalW - colW) / 2;
		WinInstanceData buttonInst;
		buttonInst.init();
		buttonInst.m_style = GWS_PUSH_BUTTON | GWS_MOUSE_TRACK;
		GameWindow *button = TheWindowManager->gogoGadgetPushButton(s_popup, WIN_STATUS_ENABLED, closeX, y, colW, rowH,
			&buttonInst, font, FALSE);
		if (button)
		{
			GXWindowLook::copy(button, buttonLook, TRUE);
			GadgetButtonSetText(button, UnicodeString(t.text[6]));
		}
		s_buttons[GXSinglePlayerCheat::COUNT] = button;
	}

	s_hiddenOptions = GXWindowLook::optionsRoot();
	if (s_hiddenOptions && !s_hiddenOptions->winIsHidden())
		s_hiddenOptions->winHide(TRUE);
	else
		s_hiddenOptions = nullptr;
	s_popup->winBringToTop();
	TheWindowManager->winSetModal(s_popup);
	TheWindowManager->winSetFocus(s_popup);
	fprintf(stderr, "[GX-CHEAT] menu opened\n");
}
