#pragma once

#include "Scene.h"

/** Scenes played for as long as each says, their values read after each tick. Engine/Play.cpp is Unreal's own, Match/Play.cpp the match's. */
namespace Against
{
	struct FSaid
	{
		FString Code, Message;
	};

	/** What came of a scene beside its trace. */
	struct FPlayed
	{
		TArray<FSaid> Warned, Refused;
		bool bRefused = false; // By the front end, in words of its own
		FString Broken;        // It doesn't build, or stops, and nothing was said of why
	};

	TMap<FScenario*, FPlayed> Play(const TArray<FScenario*>& Level);

	constexpr float Tick = 1 / 60.0f;
}
