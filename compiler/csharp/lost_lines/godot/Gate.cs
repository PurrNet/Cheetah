// A Godot game whose lines the lowering loses once it's broken on purpose (../run.mjs), which the comments name
using Godot;
using PurrNet.Cheetah;

public struct Main : IScene { }

public partial class Gate : SimulatedIdentity
{
    [Export] public PackedScene CrateScene;
    public int Open;

    [Simulate]
    void Tick()
    {
        var crate = CrateScene.Instantiate<Crate>(); // lost: undeclared
        crate.Hp = 3; // lost: unsaid
        AddChild(crate); // lost: unspawned
        if (Open > 2)
            AddSibling(CrateScene.Instantiate<Crate>()); // lost: unspawned
        Open++;
    }
}
