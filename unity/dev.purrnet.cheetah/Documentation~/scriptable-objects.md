<!-- Written by the framework's docs tool from its shared page scriptable-objects.md: edit that page and write it again, not this file. -->

# Read-only data assets

What a weapon costs, how fast a machine runs, which prefab a spell makes: numbers a designer sets once, in an asset. Simulated
code reads them straight from it. When purr builds the game, each asset is baked into read-only data the match holds, the
same on every machine.

```csharp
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

Make one with **Assets > Create > Game > Machine Spec**, and a simulated class holds it in a field, set in the Inspector:

```csharp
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

- **Which asset a field holds is the match's**: it can be changed, sent in a command, kept in a list and compared. A view reads
  the same field and gets the project's own asset, with its icon and its sounds.
- **What an asset has is read-only**: a simulated method that changes one is refused. What changes as the match runs goes in a
  field of your own.

- **Field types**: numbers and `bool`, `string`, Unity's vectors, quaternions and colors, enums, nested `[Serializable]`
  structs, arrays (`float[]`, `int[]`), prefabs, and references to other `ScriptableObject` assets.
- **A class may extend another of yours**: a `Weapon` field can hold a `Sword`, `weapon.Hit()` runs the sword's own `Hit`, and
  `weapon is Sword sword`, `weapon as Sword` and `base.Hit()` work as in any C#. A generic class can't be read by simulated code.
- **Null checks**: you can check whether the asset reference itself is set (`if (spec == null) return;`). An array field of a
  baked asset is never null: read `spec.tierMultipliers.Length` directly instead of checking `spec.tierMultipliers != null`.
- **While you play**: change a value in an asset and save the project, and the running match has it a moment later.
