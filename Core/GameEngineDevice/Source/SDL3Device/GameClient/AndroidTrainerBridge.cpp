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

// GeneralsX @feature trainer Floating Android TrainerOverlay bridge. Queues cheat IDs from JNI on
// the UI thread and dispatches MSG_GX_SINGLE_PLAYER_CHEAT on the engine thread.

#include "SDL3Device/GameClient/AndroidTrainerBridge.h"

#if defined(__ANDROID__)

#include "Common/MessageStream.h"
#include "Common/PlayerList.h"
#include "GameLogic/GXSinglePlayerCheat.h"

#include <SDL3/SDL_system.h>
#include <jni.h>

#include <cstdio>
#include <mutex>
#include <vector>

namespace
{
	std::mutex s_queueMutex;
	std::vector<int> s_pendingCheats;

	int s_lastAvailable = -1;
	int s_lastToggleMask = -1;

	bool callActivityUpdate(bool available, int toggleMask)
	{
		JNIEnv* jni = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
		jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
		if (jni == nullptr || activity == nullptr)
			return false;
		jclass activityClass = jni->GetObjectClass(activity);
		jmethodID method = jni->GetMethodID(activityClass, "updateTrainerState", "(ZI)V");
		bool called = false;
		if (method != nullptr)
		{
			jni->CallVoidMethod(activity, method, available ? JNI_TRUE : JNI_FALSE, static_cast<jint>(toggleMask));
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

void AndroidTrainerBridge::pump()
{
	const bool available = GXSinglePlayerCheat::menuAvailable();
	const int toggleMask = (available && ThePlayerList)
		? GXSinglePlayerCheat::currentToggleMask(ThePlayerList->getLocalPlayer())
		: 0;

	const int availInt = available ? 1 : 0;
	if (availInt != s_lastAvailable || toggleMask != s_lastToggleMask)
	{
		if (callActivityUpdate(available, toggleMask))
		{
			s_lastAvailable = availInt;
			s_lastToggleMask = toggleMask;
		}
	}

	std::vector<int> queued;
	{
		std::lock_guard<std::mutex> lock(s_queueMutex);
		if (!s_pendingCheats.empty())
			queued.swap(s_pendingCheats);
	}

	if (!available || !TheMessageStream || queued.empty())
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

#else

void AndroidTrainerBridge::pump() {}

#endif
