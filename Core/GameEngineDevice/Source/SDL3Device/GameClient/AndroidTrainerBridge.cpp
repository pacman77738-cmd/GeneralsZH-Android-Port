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

// GeneralsX @feature trainer Floating Android Control Dock + TrainerOverlay bridge.
// Queues cheat IDs, deselect requests and pan-lock toggles from JNI on the UI thread and
// executes them on the engine thread.

#include "SDL3Device/GameClient/AndroidTrainerBridge.h"

#if defined(__ANDROID__)

#include "Common/MessageStream.h"
#include "Common/PlayerList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GXSinglePlayerCheat.h"
#include "SDL3Device/GameClient/TouchInput.h"

#include <SDL3/SDL_system.h>
#include <jni.h>

#include <atomic>
#include <cstdio>
#include <mutex>
#include <vector>

namespace
{
	std::mutex s_queueMutex;
	std::vector<int> s_pendingCheats;
	std::atomic<bool> s_panLock(false);
	std::atomic<bool> s_pendingDeselect(false);

	int s_lastInMatch = -1;
	int s_lastCheatsAvailable = -1;
	int s_lastToggleMask = -1;
	int s_lastPanLock = -1;

	bool callActivityUpdate(bool inMatch, bool cheatsAvailable, int toggleMask, bool panLock)
	{
		JNIEnv* jni = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
		jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
		if (jni == nullptr || activity == nullptr)
			return false;
		jclass activityClass = jni->GetObjectClass(activity);
		jmethodID method = jni->GetMethodID(activityClass, "updateTrainerState", "(ZZIZ)V");
		bool called = false;
		if (method != nullptr)
		{
			jni->CallVoidMethod(
				activity,
				method,
				inMatch ? JNI_TRUE : JNI_FALSE,
				cheatsAvailable ? JNI_TRUE : JNI_FALSE,
				static_cast<jint>(toggleMask),
				panLock ? JNI_TRUE : JNI_FALSE);
			called = true;
		}
		if (jni->ExceptionCheck())
		{
			jni->ExceptionClear();
			called = false;
		}
		jni->DeleteLocalRef(activityClass);
		jni->DeleteLocalRef(activity);
		return called;
	}
}

bool AndroidTrainerBridge::isPanLockEnabled()
{
	return s_panLock.load(std::memory_order_relaxed);
}

void AndroidTrainerBridge::pump()
{
	const bool inMatch = (TheGameLogic != nullptr && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame());
	const bool cheatsAvailable = GXSinglePlayerCheat::menuAvailable();

	if (!inMatch)
		s_panLock.store(false, std::memory_order_relaxed);

	const bool panLock = s_panLock.load(std::memory_order_relaxed);
	const int toggleMask = (cheatsAvailable && ThePlayerList)
		? GXSinglePlayerCheat::currentToggleMask(ThePlayerList->getLocalPlayer())
		: 0;

	const int inMatchInt = inMatch ? 1 : 0;
	const int cheatsInt = cheatsAvailable ? 1 : 0;
	const int panLockInt = panLock ? 1 : 0;
	if (inMatchInt != s_lastInMatch || cheatsInt != s_lastCheatsAvailable ||
		toggleMask != s_lastToggleMask || panLockInt != s_lastPanLock)
	{
		if (callActivityUpdate(inMatch, cheatsAvailable, toggleMask, panLock))
		{
			s_lastInMatch = inMatchInt;
			s_lastCheatsAvailable = cheatsInt;
			s_lastToggleMask = toggleMask;
			s_lastPanLock = panLockInt;
		}
	}

	if (s_pendingDeselect.exchange(false, std::memory_order_relaxed) && inMatch)
	{
		TouchInput::cancelOrDeselect();
		fprintf(stderr, "[GX-DOCK] deselect triggered\n");
	}

	std::vector<int> queued;
	{
		std::lock_guard<std::mutex> lock(s_queueMutex);
		if (!s_pendingCheats.empty())
			queued.swap(s_pendingCheats);
	}

	if (!cheatsAvailable || !TheMessageStream || queued.empty())
		return;

	for (int cheatId : queued)
	{
		if (cheatId < 0 || cheatId >= GXSinglePlayerCheat::COUNT)
			continue;
		GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_GX_SINGLE_PLAYER_CHEAT);
		msg->appendIntegerArgument(cheatId);
		fprintf(stderr, "[GX-CHEAT] overlay sent cheat %d\n", cheatId);
	}
}

extern "C" JNIEXPORT void JNICALL
Java_com_generalsx_zerohour_GeneralsZHActivity_nativeTriggerCheat(JNIEnv*, jclass, jint cheatId)
{
	if (cheatId < 0 || cheatId >= GXSinglePlayerCheat::COUNT)
		return;
	std::lock_guard<std::mutex> lock(s_queueMutex);
	s_pendingCheats.push_back(static_cast<int>(cheatId));
}

extern "C" JNIEXPORT void JNICALL
Java_com_generalsx_zerohour_GeneralsZHActivity_nativeDeselect(JNIEnv*, jclass)
{
	s_pendingDeselect.store(true, std::memory_order_relaxed);
}

extern "C" JNIEXPORT void JNICALL
Java_com_generalsx_zerohour_GeneralsZHActivity_nativeSetPanLock(JNIEnv*, jclass, jboolean locked)
{
	s_panLock.store(locked == JNI_TRUE, std::memory_order_relaxed);
}

#else

bool AndroidTrainerBridge::isPanLockEnabled() { return false; }
void AndroidTrainerBridge::pump() {}

#endif
