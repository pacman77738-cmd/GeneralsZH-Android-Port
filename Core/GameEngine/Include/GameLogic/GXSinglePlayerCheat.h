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

// GeneralsX @feature Android port 13/11/2026 Cheats for games against the computer only (campaign,
// skirmish, Generals' Challenge), asked for by a player. The menu (CheatMenu.cpp) sends
// MSG_GX_SINGLE_PLAYER_CHEAT, and the game logic applies it (GameLogicDispatch.cpp): so the cheat is
// part of the game's record and a replay of the game repeats it. The logic refuses it whenever the
// game has more than one human player, live or in a replay, so a network game can never take one.
#pragma once

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameNetwork/GameInfo.h"
#include "GameLogic/GameLogic.h"

namespace GXSinglePlayerCheat
{
enum Cheat
{
	ADD_CASH = 0,               ///< +10000 money
	TOGGLE_INSTANT_BUILD,       ///< every unit, building and upgrade done at once (Player::buildsInstantly)
	REVEAL_MAP,                 ///< the whole map revealed
	ADD_GENERAL_POINT,          ///< one General's point (science purchase point)
	ADD_CASH_50K,               ///< +50000 money
	TOGGLE_FREE_BUILD,          ///< build without spending money (Player::buildsForFree)
	TOGGLE_IGNORE_PREREQS,      ///< ignore tech tree prerequisites (Player::ignoresPrereqs)
	TOGGLE_UNLIMITED_POWER,     ///< never suffer low power / brownout (Player::hasUnlimitedPower)
	TOGGLE_GOD_MODE,            ///< player's units and buildings take no damage (Player::hasGodMode)
	TOGGLE_NO_COOLDOWN,         ///< instant superweapons and General's powers (Player::hasNoCooldown)
	HEAL_ALL_UNITS,             ///< heal all player units and buildings
	MAX_VETERANCY_SELECTED,     ///< promote selected player units (or all) to Heroic
	KILL_SELECTED,              ///< destroy selected objects
	UNLOCK_ALL_SCIENCES,        ///< grant all grantable sciences / General's powers
	ADD_GENERAL_POINTS_5,       ///< +5 General's points
	KILL_ALL_ENEMIES,           ///< destroy all enemy units and buildings
	COUNT
};

// GeneralsX @feature trainer Toggle bitmask shared between C++ engine, CheatMenu, JNI bridge and TrainerOverlay.
enum ToggleMask
{
	MASK_INSTANT_BUILD   = 1 << 0,
	MASK_FREE_BUILD      = 1 << 1,
	MASK_IGNORE_PREREQS  = 1 << 2,
	MASK_UNLIMITED_POWER = 1 << 3,
	MASK_GOD_MODE        = 1 << 4,
	MASK_NO_COOLDOWN     = 1 << 5,
};

inline Int toggleBitForCheat(Int cheat)
{
	switch (cheat)
	{
		case TOGGLE_INSTANT_BUILD:   return MASK_INSTANT_BUILD;
		case TOGGLE_FREE_BUILD:      return MASK_FREE_BUILD;
		case TOGGLE_IGNORE_PREREQS:  return MASK_IGNORE_PREREQS;
		case TOGGLE_UNLIMITED_POWER: return MASK_UNLIMITED_POWER;
		case TOGGLE_GOD_MODE:        return MASK_GOD_MODE;
		case TOGGLE_NO_COOLDOWN:     return MASK_NO_COOLDOWN;
		default:                     return 0;
	}
}

inline Int currentToggleMask(const Player *player)
{
	if (!player)
		return 0;
	Int mask = 0;
	if (player->buildsInstantly())   mask |= MASK_INSTANT_BUILD;
	if (player->buildsForFree())     mask |= MASK_FREE_BUILD;
	if (player->ignoresPrereqs())    mask |= MASK_IGNORE_PREREQS;
	if (player->hasUnlimitedPower()) mask |= MASK_UNLIMITED_POWER;
	if (player->hasGodMode())        mask |= MASK_GOD_MODE;
	if (player->hasNoCooldown())     mask |= MASK_NO_COOLDOWN;
	return mask;
}

/// Humans in the game's own slots (TheGameInfo: skirmish, General's Challenge, network game, or the
/// slots a replay recorded). A campaign mission has no slots, so it counts none.
/// GeneralsX @bugfix Android port 09/12/2026 This used to count the map's sides flagged human, but
/// campaign maps flag scripted sides human too (MD_CHI01: CINE_IntroChina, CINE_IntroGla,
/// PlyrAmerica; MD_USA04: five), so the cheats worked only in the few missions with one such side
/// (issue #104: USA mission 1 yes, the next missions no).
inline Int humanSlots()
{
	Int humans = 0;
	if (TheGameInfo)
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = TheGameInfo->getConstSlot(i);
			if (slot && slot->isHuman())
				++humans;
		}
	return humans;
}

/// Logic side, the same on every machine and in a replay: never in a LAN or online game, and never
/// replaying one (a replay's mode is GAME_REPLAY, so its recorded slots decide).
inline Bool allowedInLogic()
{
	return TheGameLogic && !TheGameLogic->isInMultiplayerGame() && humanSlots() <= 1;
}

inline Bool menuAvailable()
{
	return TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()
		&& !TheGameLogic->isInReplayGame() && allowedInLogic();
}
}
