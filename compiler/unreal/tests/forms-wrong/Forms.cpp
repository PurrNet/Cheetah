// C++ the match can't have, each said where it is
#include "CoreMinimal.h"
#include "Simulated.h"

UCLASS()
class AForms : public ASimulatedActor
{
	GENERATED_BODY()
	UPROPERTY() int32 Hp = 1;

	SIMULATE() void OnAPlatform()
	{
#if PLATFORM_WINDOWS
		Hp = 4;
#endif
#if WITH_EDITOR
		Hp = Unknown(4);
#elif 2 + 2 == 4 && defined(__cplusplus)
		Hp = 5;
#endif
	}

	SIMULATE() void InABuild()
	{
#ifndef SOMEONES_OWN
		Hp = 4;
#endif
	}

	SIMULATE() void Octal() { Hp = 089; }
	SIMULATE() void Comma() { for (int32 I = 0, J = 4; I < J; I++, J--) Hp++; }
	SIMULATE() void Jumps() { if (Hp) goto End; Hp = 1; End: Hp = 2; }
	SIMULATE() void Unsigned() { unsigned int N = 3; Hp = N; }
	SIMULATE() void Raw() { FString Said = R"(go)"; Hp = Said.Len(); }
	SIMULATE() void Apart() { auto [A, B] = Two(); Hp = A; }
};
