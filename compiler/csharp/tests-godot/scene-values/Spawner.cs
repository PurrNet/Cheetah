using System.Collections.Generic;
using System.Linq;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

public struct Wave
{
    public PackedScene What;
    public int Count;
}

// A PackedScene is a value: from another node, a condition, a local, a parameter, a list, an array, a dictionary, a struct
public partial class Spawner : SimulatedIdentity
{
    [Export] public PackedScene UnitScene;
    [Export] public PackedScene RareScene;
    [Export] public PackedScene BallScene;
    [Export] public PackedScene AnyScene;
    [Export] public PackedScene ShownScene;
    [Export] public PackedScene[] Waves;
    [Export] public Spawner Other;
    public PackedScene Next;
    public List<PackedScene> Queue = new();
    public Dictionary<int, PackedScene> ByLevel = new();
    public Wave Current;
    public Unit Kept;
    public List<Unit> Held = new();
    public int Seen;
    public bool Lucky;

    [On<Events.Spawned>]
    void FromOther()
    {
        if (Other == null) return;
        var unit = Other.UnitScene.Instantiate<Unit>();
        unit.Hp = 3;
        AddChild(unit);
        AddChild((Lucky ? RareScene : Other.UnitScene).Instantiate<Unit>());
        var one = Lucky ? RareScene.Instantiate<Unit>() : UnitScene.Instantiate<Unit>();
        one.Position = Vector3.Up;
        AddSibling(one);
    }

    [On<Events.Spawned>]
    void ByName()
    {
        var scene = Lucky ? RareScene : UnitScene;
        if (scene == null) return;
        AddChild(scene.Instantiate<Unit>());
        Make(scene, 4);
        Make(Next ?? UnitScene, 5);
        AddChild(Pick(2).Instantiate<Unit>());
    }

    void Make(PackedScene scene, int hp)
    {
        var unit = scene.Instantiate<Unit>();
        unit.Hp = hp;
        AddChild(unit);
    }

    PackedScene Pick(int level) => level > 1 ? RareScene : UnitScene;

    [On<Events.Spawned>]
    void Collected()
    {
        Queue.Add(UnitScene);
        Queue.Add(RareScene);
        foreach (var scene in Queue)
            AddChild(scene.Instantiate<Unit>());
        for (int i = 0; i < Waves.Length; i++)
            if (Waves[i] != null)
                AddChild(Waves[i].Instantiate<Unit>());
        ByLevel[1] = UnitScene;
        if (ByLevel.TryGetValue(1, out var found))
            AddChild(found.Instantiate<Unit>());
        Current = new Wave { What = RareScene, Count = 2 };
        for (int i = 0; i < Current.Count; i++)
            AddChild(Current.What.Instantiate<Unit>());
    }

    // One field, given one scene and then another
    [Simulate]
    void Turns()
    {
        if (Next == null) Next = UnitScene;
        if (Next == RareScene) Seen++;
        if (Next is not null && Next != UnitScene) Seen--;
        var unit = Next.Instantiate<Unit>();
        Next = RareScene;
        unit.Hp = Seen;
        AddChild(unit);
    }

    // A scene the code names
    static readonly PackedScene Coin = GD.Load<PackedScene>("res://pickups/coin-2.tscn");
    const string BallPath = "res://ball.tscn";

    [On<Events.Spawned>]
    void Named()
    {
        var coin = Coin.Instantiate<Unit>();
        coin.Hp = 2;
        AddChild(coin);
        var ball = GD.Load<PackedScene>(BallPath).Instantiate<Ball>();
        ball.LinearVelocity = Vector3.Up;
        AddChild(ball);
        var scene = ResourceLoader.Load<PackedScene>("res://ball.tscn");
        AddSibling(scene.Instantiate<Ball>());
        AddChild((Lucky ? Coin : UnitScene).Instantiate<Unit>());
        Queue.Add(Coin);
        Next = GD.Load<PackedScene>("res://pickups/coin-2.tscn");
        if (Next == Coin) Seen++;
    }

    // A body from where it was kept: it has a place in the match from its Spawn on, and `AddChild` says nothing more
    public List<Ball> Thrown = new();
    public Dictionary<int, Ball> ById = new();

    [On<Events.Spawned>]
    void Taken()
    {
        Thrown.Add(BallScene.Instantiate<Ball>());
        AddChild(Thrown.Last());
        ById[2] = BallScene.Instantiate<Ball>();
        if (ById.TryGetValue(2, out var ball)) AddChild(ball);
    }

    // What is under a made root is there in the line after, before it's added and after
    [On<Events.Spawned>]
    void Under()
    {
        var unit = UnitScene.Instantiate<Unit>();
        unit.Gun.Hp = 5; // expect: PCS0938
        AddChild(unit);
        unit.Gun.Hurt(1);
        Seen = unit.GetChildCount() + unit.GetChild<Unit>(0).Hp; // expect: PCS0938
        unit.Target = unit.Gun;
        if (unit.GetParent() == this) Seen++;
        var ball = BallScene.Instantiate<Ball>();
        AddChild(ball);
        ball.ApplyCentralImpulse(Vector3.Up);
    }

    // Kept in a field and in a list before it's added, and moved after
    [On<Events.Spawned>]
    void KeptFirst()
    {
        Kept = UnitScene.Instantiate<Unit>();
        Kept.Hp = 9;
        AddChild(Kept);
        Kept.Position += Vector3.Up;
        for (int i = 0; i < 3; i++)
            Held.Add(UnitScene.Instantiate<Unit>());
        foreach (var one in Held)
            AddChild(one); // expect: PCS0938
        Unit late;
        if (Lucky) late = RareScene.Instantiate<Unit>();
        else late = UnitScene.Instantiate<Unit>();
        AddSibling(late);
        AddChild(Made(3));
        Setup(BallScene.Instantiate<Ball>());
    }

    Unit Made(int hp)
    {
        var unit = UnitScene.Instantiate<Unit>();
        unit.Hp = hp;
        return unit;
    }

    void Setup(Ball ball)
    {
        ball.Bounces = 2;
        AddChild(ball);
    }

    // A root as its own class where the field says one above it, and as a node of Godot's
    [On<Events.Spawned>]
    void AsOthers()
    {
        var boss = RareScene.Instantiate<Boss>();
        boss.Rage = 2;
        boss.Hp = 50;
        boss.Position = new Vector3(Seen, 0f, 0f);
        AddChild(boss);
        var any = AnyScene.Instantiate<Node3D>();
        any.Position = Vector3.Up * Seen;
        AddChild(any);
        AddChild(AnyScene.Instantiate());
        var cast = (Unit)UnitScene.Instantiate();
        AddChild(cast);
        Unit held = RareScene.Instantiate<Boss>();
        held.Drops = Coin;
        AddChild(held);
        if (held.Drops != null) AddChild(held.Drops.Instantiate<Unit>());
    }

    // Each value is worked out once, in the order the lines have them
    int Roll() => ++Seen;

    [On<Events.Spawned>]
    void InOrder()
    {
        var unit = Pick(Roll()).Instantiate<Unit>();
        unit.Position = Vector3.Up * Roll();
        unit.Hp = Roll();
        unit.Hp = Roll();
        AddChild(unit);
        unit.GlobalPosition = Vector3.Right * Roll();
    }

    void Drop() => AddChild(UnitScene.Instantiate<Unit>());

    [On<Events.Spawned>]
    void Dropped() => Drop();

    // A View has the node's own scene, whether the match instantiates it too or not
    [Simulate]
    void Drawn()
    {
        View(() =>
        {
            GetTree().CurrentScene.AddChild(UnitScene.Instantiate<Node3D>());
            GetTree().CurrentScene.AddChild(ShownScene.Instantiate<Node3D>());
        });
    }

    [View]
    void Shows() => GetTree().CurrentScene.AddChild(BallScene.Instantiate<Node3D>());
}
