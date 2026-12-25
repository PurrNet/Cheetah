using Godot;
using PurrNet.Cheetah;

// What a node code makes can't be given before it is in the match
public partial class BadSpawn : SimulatedIdentity
{
    [Export] public PackedScene CrateScene;

    [Simulate]
    void Make()
    {
        var crate = CrateScene.Instantiate<BadSlides>();
        crate.Velocity = Vector3.One;
        crate.Position = Position + crate.Velocity * 1.5f; // expect: PGC0003
        crate.Scale = Vector3.One; // expect: PGC0003
        crate.CollisionLayer = 2; // expect: PGC0003
        AddSibling(crate);
    }

    public bool Skip;
    public int Joined;

    [Simulate]
    void CountJoined()
    {
        var crate = CrateScene.Instantiate<BadSlides>();
        var speed = Vector3.One;
        crate.Velocity = speed;
        Joined++; // expect: PCS0200
        crate.Position = Position;
        AddSibling(crate);
    }

    [Simulate]
    void OtherScene()
    {
        foreach (var other in FindAll<BadSpawn>())
        {
            var crate = other.CrateScene.Instantiate<BadSlides>(); // expect: PGC0003
            AddSibling(crate);
            var second = other.CrateScene.Instantiate() as BadSlides; // expect: PGC0003
            AddChild(second);
        }
    }

    [Simulate]
    void AttachComponent()
    {
        var crate = CrateScene.Instantiate<BadSlides>();
        crate.AddComponent(new Visibility()); // expect: PCS0200
        AddSibling(crate);
    }

    [Simulate]
    void Interrupted()
    {
        var crate = CrateScene.Instantiate<BadSlides>();
        if (Skip) return;
        AddSibling(crate); // expect: PCS0200
    }

    [Export] public PackedScene OtherCrate;

    [Simulate]
    void ChooseScene()
    {
        var crate = (Skip ? CrateScene : OtherCrate).Instantiate<BadSlides>(); // expect: PGC0003
        AddChild(crate);
    }

    [Simulate]
    void AssignSpawn()
    {
        BadSlides crate;
        if (Skip) crate = CrateScene.Instantiate<BadSlides>(); // expect: PGC0003
        else crate = OtherCrate.Instantiate<BadSlides>(); // expect: PGC0003
        AddSibling(crate); // expect: PCS0200
    }
}
