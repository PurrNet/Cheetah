#pragma once

#include "GameFramework/PlayerInput.h"
#include "Misc/EngineVersionComparison.h"

/** A finger on the screen, as each Unreal is told of one. */
inline void SayTouch(UPlayerInput& Input, ETouchIndex::Type Finger, ETouchType::Type How, const FVector2D& At, float Force)
{
#if UE_VERSION_OLDER_THAN(5, 8, 0)
	Input.InputTouch(INPUTDEVICEID_NONE, uint32(Finger), How, At, Force, 0, 0);
#else
	Input.InputTouch(FTouchId(INPUTDEVICEID_NONE, Finger), How, At, Force, 0);
#endif
}
