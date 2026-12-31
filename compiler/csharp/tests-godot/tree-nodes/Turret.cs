using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Adds nodes to the tree's own: the root, which keeps them when the scene changes, the scene the match has, and `Owner`, the
// root of the scene a node was placed in
public partial class Turret : SimulatedIdentity
{
    [Export] public PackedScene Flare;
    [Export] public PackedScene ShellScene;
    [Export] public Turret Other;
    public float Heat;
    public Turret Last;

    [Simulate]
    void Kept()
    {
        var kept = Flare.Instantiate<Turret>();
        kept.Heat = 2f;
        GetTree().Root.AddChild(kept);
        Last = kept;
        GetTree().Root.AddChild(ShellScene.Instantiate<Shell>());
        Last = Flare.Instantiate<Turret>();
        GetTree().Root.AddChild(Last);
        if (Heat > 3f)
            GetTree().ChangeSceneToFile("res://arena.tscn");
    }

    [Simulate]
    void InScene()
    {
        var one = Flare.Instantiate<Turret>();
        GetTree().CurrentScene.AddChild(one);
        one.GlobalPosition = new Vector3(1, 0, 0);
        var shell = ShellScene.Instantiate<Shell>();
        shell.Speed = 4f;
        GetTree().CurrentScene.AddChild(shell);
        GetTree().CurrentScene?.AddChild(Flare.Instantiate<Turret>());
        GetTree().CurrentScene.AddSibling(Flare.Instantiate<Turret>());
    }

    [Simulate]
    void Owned()
    {
        var one = Flare.Instantiate<Turret>();
        one.Position = new Vector3(0, 1, 0);
        Owner.AddChild(one);
        one.GlobalPosition = new Vector3(0, 2, 0);
        ((Turret)Other.Owner).AddChild(Flare.Instantiate<Turret>());
        GetOwner<Node3D>().AddChild(Flare.Instantiate<Turret>());
        var shell = ShellScene.Instantiate<Shell>();
        Owner.AddChild(shell);
        shell.GlobalPosition = Position;
    }

    // Beside an owner is under what that is under, or under the root where it's the scene's own: what is there stays
    [Simulate]
    void Beside()
    {
        var one = Flare.Instantiate<Turret>();
        Owner.AddSibling(one);
        one.GlobalPosition = new Vector3(0, 3, 0);
        GetOwner<Node3D>()?.AddSibling(Flare.Instantiate<Turret>());
        var shell = ShellScene.Instantiate<Shell>();
        Owner.AddSibling(shell);
        shell.Speed = 5f;
        Near().Owner.AddSibling(Flare.Instantiate<Turret>());
        Near().Owner.AddSibling(ShellScene.Instantiate<Shell>());
        Last = Flare.Instantiate<Turret>();
        Near().Owner.AddSibling(Last);
    }

    [Simulate]
    void BesideOther()
    {
        if (Other == null) return;
        ((Turret)Other.Owner).AddSibling(Flare.Instantiate<Turret>());
        Other.Owner.CallDeferred(MethodName.AddSibling, ShellScene.Instantiate<Shell>());
    }

    Turret Near()
    {
        Heat += 1f;
        return Other;
    }

    // A local that names one of them is that
    [Simulate]
    void Named()
    {
        var tree = GetTree();
        Node world = tree.CurrentScene;
        var one = Flare.Instantiate<Turret>();
        if (Heat > 1f)
            world.AddChild(one);
        else
            tree.Root.AddChild(one);
        if (world.Name == "Arena")
            Heat = 0f;
    }

    // Godot adds these as its frame ends, and the match as its tick does, like any other
    [Simulate]
    void Later()
    {
        if (Other == null) return;
        var one = Flare.Instantiate<Turret>();
        one.Heat = 4f;
        CallDeferred(Node.MethodName.AddChild, one);
        one.Position = new Vector3(1, 0, 0);
        var two = Flare.Instantiate<Turret>();
        Other.CallDeferred("add_child", two);
        CallDeferred(MethodName.AddSibling, Flare.Instantiate<Turret>());
        GetTree().Root.CallDeferred(MethodName.AddChild, ShellScene.Instantiate<Shell>());
        GetTree().CurrentScene.CallDeferred("add_child", Flare.Instantiate<Turret>());
        var three = Flare.Instantiate<Turret>();
        Callable.From(() => GetTree().Root.AddChild(three)).CallDeferred();
        three.Heat = 5f;
        Callable.From(() => { AddChild(ShellScene.Instantiate<Shell>()); }).CallDeferred();
        var four = Flare.Instantiate<Turret>();
        new Callable(this, MethodName.AddChild).CallDeferred(four);
        new Callable(Other, "add_child").CallDeferred(Flare.Instantiate<Turret>());
        new Callable(Owner, MethodName.AddSibling).CallDeferred(Flare.Instantiate<Turret>());
        new Callable(method: Node.MethodName.AddChild, target: GetTree().Root).CallDeferred(Flare.Instantiate<Turret>());
    }

    void Drop() => GetTree().CurrentScene.AddChild(Flare.Instantiate<Turret>());

    [Simulate]
    void Drops() => Drop();

    // The scene's own node goes on when the scene does
    [On<Events.EarlySpawned>]
    void Stay(Events.EarlySpawned e) => Reparent(GetTree().Root);
}
