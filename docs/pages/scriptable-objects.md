---
title: Read-only data assets
features: [scene-authoring]
engines: [unity, unreal]
---

What a weapon costs, how fast a machine runs, which prefab a spell makes: numbers a designer sets once, in an asset. Simulated
code reads them straight from it. When purr builds the game, each asset is baked into read-only data the match holds, the
same on every machine.

```csharp unity
[CreateAssetMenu(menuName = "Game/Machine Spec")]
public class MachineSpec : ScriptableObject
{
    public float baseSpeed = 6f;
    public int maxCharge = 12;
    public string label = "Kiln-Mk4";
    public float[] tierMultipliers = { 1f, 1.5f, 2.25f, 3f };
    public MachineSpec next;

    public float SpeedAt(int tier) => baseSpeed * tierMultipliers[Mathf.Clamp(tier, 0, tierMultipliers.Length - 1)];
}
```

```cpp unreal file=MachineSpec.h
#pragma once

#include "Engine/DataAsset.h"
#include "Simulated.h"
#include "MachineSpec.generated.h"

UCLASS(BlueprintType)
class UMachineSpec : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) float BaseSpeed = 600;
	UPROPERTY(EditAnywhere) int32 MaxCharge = 12;
	UPROPERTY(EditAnywhere) FString Label = TEXT("Kiln-Mk4");
	UPROPERTY(EditAnywhere) TArray<float> TierMultipliers = { 1, 1.5f, 2.25f, 3 };
	UPROPERTY(EditAnywhere) TObjectPtr<UMachineSpec> Next;

	float SpeedAt(int32 Tier) const { return BaseSpeed * TierMultipliers[FMath::Clamp(Tier, 0, TierMultipliers.Num() - 1)]; }
};
```

:::unity
Make one with **Assets > Create > Game > Machine Spec**, and a simulated class holds it in a field, set in the Inspector:
:::

:::unreal
Make one in the Content Browser with **Add > Miscellaneous > Data Asset**, and a simulated class holds it in a property, set in
Details:
:::

```csharp unity
public class Forge : SimulatedIdentity
{
    public MachineSpec spec;
    public int tier;
    public float effectiveSpeed;

    [Simulate]
    void Step()
    {
        if (spec == null) return;
        effectiveSpeed = spec.SpeedAt(tier);
    }

    [Command, WithOwnership]
    void Upgrade()
    {
        if (spec != null && spec.next != null) spec = spec.next;
    }
}
```

```cpp unreal file=Forge.h
#pragma once

#include "MachineSpec.h"
#include "Simulated.h"
#include "Forge.generated.h"

UCLASS()
class AForge : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<UMachineSpec> Spec;
	UPROPERTY(EditAnywhere) int32 Tier = 0;
	UPROPERTY() float EffectiveSpeed = 0;

	SIMULATE() void Step()
	{
		if (!Spec) return;
		EffectiveSpeed = Spec->SpeedAt(Tier);
	}

	COMMAND(WithOwnership) void Upgrade()
	{
		if (Spec && Spec->Next) Spec = Spec->Next;
	}
};
```

- **Which asset a field holds is the match's**: it can be changed, sent in a command, kept in a list and compared. A view reads
  the same field and gets the project's own asset, with its icon and its sounds.
- **What an asset has is read-only**: a simulated method that changes one is refused. What changes as the match runs goes in a
  field of your own.

:::unity
- **Field types**: numbers and `bool`, `string`, Unity's vectors, quaternions and colors, enums, nested `[Serializable]`
  structs, arrays (`float[]`, `int[]`), prefabs, and references to other `ScriptableObject` assets.
- **Null checks**: you can check whether the asset reference itself is set (`if (spec == null) return;`). An array field of a
  baked asset is never null: read `spec.tierMultipliers.Length` directly instead of checking `spec.tierMultipliers != null`.
:::

:::unreal
- **Property types**: numbers, `bool`, `FString`, vectors, enums, a `USTRUCT`, a `TArray` of those, a `TSubclassOf` of a
  simulated class, and other data assets. A texture or a sound can be there too, for a widget or a `VIEW_CALL()` to read.
- **A class can derive from another**: `UBow : public UWeapon`. A `UWeapon` property holds either, its virtual methods are each
  one's own, and `Cast<UBow>(Weapon)` asks which it is.
- **Blueprints** have them too: derive a Blueprint from `PrimaryDataAsset`, add variables, and make assets of it with **Data
  Asset**. A simulated graph reads the variables, casts them, and takes one set on a pin.
- **While you play**: a value changed in an open data asset goes into the running match once you let go of it.
:::

:::unreal
## Data Tables
A table of many weapons, enemies or waves is baked the same way, each of its rows as read-only data. Its row is a `USTRUCT` that
derives from `FTableRowBase`, and simulated code asks the table as Unreal does:

```cpp unreal project=tables file=WeaponRow.h
#pragma once

#include "Engine/DataTable.h"
#include "Simulated.h"
#include "WeaponRow.generated.h"

class UTexture2D;

USTRUCT(BlueprintType)
struct FWeaponRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) FString Label;
	UPROPERTY(EditAnywhere) int32 Damage = 5;
	UPROPERTY(EditAnywhere) FName Better; // The row it's upgraded to
	UPROPERTY(EditAnywhere) TObjectPtr<UTexture2D> Icon;
};
```

An Actor that has the table, and the name of its row:

```cpp unreal project=tables file=Hunter.h
#pragma once

#include "WeaponRow.h"
#include "Hunter.generated.h"

UCLASS()
class AHunter : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<UDataTable> Weapons;
	UPROPERTY(EditAnywhere) FName Weapon = TEXT("Knife");
	UPROPERTY() int32 Strength = 0;

	SIMULATE() void Arm()
	{
		const FWeaponRow* Row = Weapons->FindRow<FWeaponRow>(Weapon, TEXT("Arm"));
		if (Row) Strength = Row->Damage;
	}

	COMMAND(WithOwnership) void Upgrade()
	{
		const FWeaponRow* Row = Weapons->FindRow<FWeaponRow>(Weapon, TEXT("Upgrade"));
		if (Row && !Row->Better.IsNone()) Weapon = Row->Better;
	}

	// This machine's: what only Unreal has of the row
	UFUNCTION(BlueprintPure) UTexture2D* GetIcon() const
	{
		const FWeaponRow* Row = Weapons ? Weapons->FindRow<FWeaponRow>(Weapon, TEXT("Icon")) : nullptr;
		return Row ? Row->Icon : nullptr;
	}
};
```

- **Keep the row's name**, an `FName`, or an `FDataTableRowHandle`, which has its table too and is picked in Details. Both are
  sent in a command. A `FWeaponRow*` is for the lines that read it, and `Held = *Row` keeps a copy you can change.
- `GetRow`, `GetAllRows`, `ForeachRow` and `GetRowNames` are there too. A graph has **Get Data Table Row**, **Get Data Table Row
  Names** and **Does Data Table Row Exist**, with the project's row structs or ones made in the Content Browser.
- **A row changed while you play** goes into the running match, as a data asset's value does.
:::
