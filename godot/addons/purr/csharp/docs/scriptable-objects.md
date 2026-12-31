<!-- Written by the framework's docs tool from its shared page scriptable-objects.md: edit that page and write it again, not this file. -->

# Read-only data assets

What a weapon costs, how fast a machine runs, which prefab a spell makes: numbers a designer sets once, in an asset. Simulated
code reads them straight from it. When purr builds the game, each asset is baked into read-only data the match holds, the
same on every machine.

```csharp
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

Make one in the FileSystem dock with **Create New > Resource**, saved as a `.tres` file, and a simulated class holds it in a
field, set in the Inspector:

```csharp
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

- **Which asset a field holds is the match's**: it can be changed, sent in a command, kept in a list and compared. A view reads
  the same field and gets the project's own asset, with its icon and its sounds.
- **What an asset has is read-only**: a simulated method that changes one is refused. What changes as the match runs goes in a
  field of your own.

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

```csharp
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
