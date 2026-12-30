using Godot;
using PurrNet.Cheetah;

// What a node code makes can't be given
public partial class BadSpawn : SimulatedIdentity
{
    [Export] public PackedScene CrateScene;

    [Simulate]
    void Make()
    {
        var crate = CrateScene.Instantiate<BadSlides>();
        crate.Velocity = Vector3.One;
        crate.Scale = Vector3.One; // expect: PGC0003
        crate.Position = Position + crate.Velocity * 1.5f;
        crate.Scale = Vector3.One; // expect: PCS0510
        AddSibling(crate);
    }

}
