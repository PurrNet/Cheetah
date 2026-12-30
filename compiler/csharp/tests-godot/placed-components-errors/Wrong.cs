// What the Inspector sets of a .purr component's field that Godot has no [Export] for is a property of its node's class
// (`target_`, `kit__armor`), and nothing of the match's: code names the field
using Godot;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Arena;

public partial class Champion : ArenaFighter
{
    public int Orders;

    [Simulate]
    void Tick()
    {
        Orders += health;
        kit.armor += 1f;
        target_ = null; // expect: PCS0945
        kit__armor = 2f; // expect: PCS0945
        if (points_.Count > 0) Orders++; // expect: PCS0945
    }

    [Simulate]
    static void Ask(ArenaFighter p)
    {
        p.kit__armor += 1f; // expect: PCS0945
        p.health = p.by_; // expect: PCS0945
    }
}

public partial class Menu : Label
{
    [Export] public ArenaFighter Target;

    void Pressed()
    {
        Target.by_ = 2; // expect: PCS0945
        Target.kit__armor = 9f; // expect: PCS0945
        Target.by = default; // expect: PCS0506
        Text = $"{Target.kit__armor}";
    }
}
