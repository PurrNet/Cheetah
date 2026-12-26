#pragma once
#include "Simulated.h"

// A game may have several inputs, but none derives from another
USTRUCT() struct FAim : public FMatchInput { GENERATED_BODY()  UPROPERTY() float Yaw = 0; };
USTRUCT() struct FLook : public FMatchInput { GENERATED_BODY()  UPROPERTY() float Pitch = 0; };
USTRUCT() struct FFine : public FAim { GENERATED_BODY()  UPROPERTY() float Roll = 0; };
