// A row of a Data Table keeps what the match can hold; what only Unreal has is said where it's read
#include "Engine/DataTable.h"
USTRUCT(BlueprintType) struct FWeaponRow : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere) int32 Damage = 5;
	UPROPERTY(EditAnywhere) TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere) TSoftObjectPtr<USoundBase> Fire;
	UPROPERTY(EditAnywhere) FLinearColor Tint = FLinearColor(1.f, 0.f, 0.f);
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<UTexture2D>> Skins;
	UPROPERTY(EditAnywhere) TMap<FName, FText> Names;
};

UCLASS() class AGun : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FWeaponRow Now;
	SIMULATE() void Tick()
	{
		Now.Damage += 1;
		if (Now.Icon) Now.Damage = 0;
		Now.Tint = FLinearColor::White;
		int32 Count = Now.Skins.Num();
		Now = FWeaponRow{.Damage = 3, .Fire = nullptr};
	}
};
