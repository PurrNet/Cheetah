---
title: Read-only data assets
features: [scene-authoring]
engines: [unity, godot, godot-csharp, unreal]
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

```gdscript godot file=machine_spec.gd
class_name MachineSpec
extends Resource

@export var base_speed := 6.0
@export var max_charge := 12
@export var label := "Kiln-Mk4"
@export var tier_multipliers: Array[float] = [1.0, 1.5, 2.25, 3.0]
@export var next: MachineSpec


func speed_at(tier: int) -> float:
	return base_speed * tier_multipliers[clampi(tier, 0, tier_multipliers.size() - 1)]
```

```csharp godot-csharp file=MachineSpec.cs
[GlobalClass]
public partial class MachineSpec : Resource
{
    [Export] public float BaseSpeed = 6f;
    [Export] public int MaxCharge = 12;
    [Export] public string Label = "Kiln-Mk4";
    [Export] public float[] TierMultipliers = { 1f, 1.5f, 2.25f, 3f };
    [Export] public MachineSpec Next;

    public float SpeedAt(int tier) => BaseSpeed * TierMultipliers[Mathf.Clamp(tier, 0, TierMultipliers.Length - 1)];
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

:::godot godot-csharp
Make one in the FileSystem dock with **Create New > Resource**, saved as a `.tres` file, and a simulated class holds it in a
field, set in the Inspector:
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

```gdscript godot file=forge.gd
class_name Forge
extends SimulatedIdentity

@export var spec: MachineSpec
@export var tier := 0
var effective_speed := 0.0


#@simulate
func _step(_delta: float) -> void:
	if spec == null:
		return
	effective_speed = spec.speed_at(tier)


#@command @with_ownership
func upgrade() -> void:
	if spec != null and spec.next != null:
		spec = spec.next
```

```csharp godot-csharp file=Forge.cs
public partial class Forge : SimulatedIdentity
{
    [Export] public MachineSpec Spec;
    [Export] public int Tier;
    public float EffectiveSpeed;

    [Simulate]
    void Step()
    {
        if (Spec == null) return;
        EffectiveSpeed = Spec.SpeedAt(Tier);
    }

    [Command, WithOwnership]
    void Upgrade()
    {
        if (Spec != null && Spec.Next != null) Spec = Spec.Next;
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
- **A class may extend another of yours**: a `Weapon` field can hold a `Sword`, `weapon.Hit()` runs the sword's own `Hit`, and
  `weapon is Sword sword`, `weapon as Sword` and `base.Hit()` work as in any C#. A generic class can't be read by simulated code.
- **Null checks**: you can check whether the asset reference itself is set (`if (spec == null) return;`). An array field of a
  baked asset is never null: read `spec.tierMultipliers.Length` directly instead of checking `spec.tierMultipliers != null`.
- **While you play**: change a value in an asset and save the project, and the running match has it a moment later.
:::

:::godot
- **Field types**: exported numbers and `bool`, `String`, vectors, quaternions and colors, enums, typed arrays of those
  (`Array[int]`), a `PackedScene` of a simulated class, and other Resources of yours. A texture or a sound can be there too, for
  a view to read. A `Dictionary` can be there, and simulated code can't read it.
- **A class simulated code reads has a `class_name`**. It may extend another of yours: a `Weapon` field can hold a `Sword`,
  `weapon.hit()` runs the sword's own `hit`, and `weapon is Sword`, `weapon as Sword` and `super()` work as in Godot.
- **A variable without `@export`** isn't saved in the file, so simulated code can't read it (PGD0208). Nor can it read one that
  starts with `_`, or has a getter.
- **A Resource only your views read** has none of these limits: it stays Godot's own. Hold it in a variable that starts with `_`.

## Find one by its path
`load` gives the Resource saved at a path, and the path can be worked out as the game runs. Keep a short id in the match and
there is no list to fill in: save a new `.tres` in the folder and code finds it.

```gdscript godot file=locker.gd
class_name Locker
extends SimulatedIdentity

var chosen: MachineSpec


#@command @with_ownership
func choose(id: String) -> void:
	var spec: MachineSpec = load("res://machines/%s.tres" % id)
	if spec != null:
		chosen = spec
```

The type says which class to look for: `var spec: MachineSpec = load(path)`, or `load(path) as MachineSpec`. The path starts with
`res://`. Where no Resource of that class is saved, `load` gives null and the log names the path. A path written whole is checked
when the game builds. An export must have the files code can load: it stops and names the ones its preset leaves out.
:::

:::godot-csharp
- **Field types**: exported numbers and `bool`, `string`, Godot's vectors, quaternions and colors, enums, arrays (`float[]`,
  `int[]`), a `PackedScene` of a simulated class, and other Resources of yours. A texture or a sound can be there too, for a
  view to read. Use an array in place of a `Godot.Collections.Array`.
- **A class can extend another**: `Bow : Weapon`, and `Weapon` can be abstract. A `Weapon` field holds either, its virtual methods
  are each one's own, and `is Bow`, `as Bow` and `OfType<Bow>()` ask which it is. A generic class is refused (PCS0565).
- **A field without `[Export]`** isn't saved in the file, so simulated code can't read it (PCS0566).
- **A Resource only your views read** has none of these limits: it stays Godot's own.

## Find one by its path
`GD.Load` gives the Resource saved at a path, and the path can be worked out as the game runs. Keep a short id in the match and
there is no list to fill in: save a new `.tres` in the folder and code finds it.

```csharp godot-csharp file=Locker.cs
public partial class Locker : SimulatedIdentity
{
    public MachineSpec Chosen;

    [Command, WithOwnership]
    void Choose(string id)
    {
        var spec = GD.Load<MachineSpec>($"res://machines/{id}.tres");
        if (spec != null) Chosen = spec;
    }
}
```

The path starts with `res://`. Where no Resource of that class is saved, `GD.Load` gives null and the log names the path. A path
written whole is checked when the game builds. An export must have the files code can load: it stops and names the ones its
preset leaves out.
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
