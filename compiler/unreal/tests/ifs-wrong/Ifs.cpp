// What a class or an enum has under an #if two machines may answer differently
#include "CoreMinimal.h"
#include "Simulated.h"

UENUM()
enum class EMode : uint8
{
	Calm,
#if UE_BUILD_SHIPPING
	Loud,
#endif
	Last
};

UCLASS()
class AIfs : public ASimulatedActor
{
	GENERATED_BODY()
	UPROPERTY() int32 Hp = 1;
	UPROPERTY() EMode Mode = EMode::Calm;
#if PLATFORM_WINDOWS
	UPROPERTY() int32 Mp = 1;
#endif
#if WITH_EDITOR
	SIMULATE() void OnlyThere() { Hp = Unknown(); }
#endif
#if DO_CHECK
	SIMULATE() void Checks() { Hp = 1; }
#endif
};
