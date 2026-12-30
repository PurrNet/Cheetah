using System.Collections.Generic;
using System.Linq;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

public struct Drop
{
    public PackedScene What;
    public int Weight;
}

// The other ways C# hands a PackedScene on: a switch, `??=`, a property, `out`, a queue, a map's entries, a tuple, a function in a method
public partial class Picker : SimulatedIdentity
{
    [Export] public PackedScene A, B;
    [Export] public PackedScene C { get; set; }
    [Export] public PackedScene CrateScene;
    [Export] public PackedScene Coin = GD.Load<PackedScene>("res://pickups/coin-2.tscn");
    [Export] public PackedScene[] Waves = new PackedScene[3];
    [Export] public Marker3D Muzzle;
    static PackedScene Fast => (PackedScene)GD.Load("res://ball.tscn");
    PackedScene Best => Level > 3 ? A : B;
    public PackedScene Next, First, Second;
    public Queue<PackedScene> Line = new();
    public Dictionary<string, PackedScene> Names = new();
    public List<Drop> Drops = new();
    public int Level;

    [On<Events.Spawned>]
    void Switches()
    {
        var scene = Level switch { 1 => A, 2 => B, _ => C };
        AddChild(scene.Instantiate<Unit>());
        PackedScene other = Level switch { > 3 => Coin, _ => null };
        if (other is null) return;
        AddChild(other.Instantiate<Unit>());
        Next ??= A;
        AddChild(Next.Instantiate<Unit>());
        AddChild(Best.Instantiate<Unit>());
        AddChild(Fast.Instantiate<Ball>());
        AddChild(Coin.Instantiate<Unit>());
        PackedScene picked = null;
        if (Level > 2) picked = Coin;
        if (picked != null) AddChild(picked.Instantiate<Unit>());
        if (TryPick(out var given)) AddChild(given.Instantiate<Unit>());
        (First, Second) = (Second, First);
        if (First != null) AddChild(First.Instantiate<Unit>());
        if (Second != null) AddChild(Second.Instantiate<Unit>());
    }

    bool TryPick(out PackedScene scene)
    {
        scene = A;
        return scene != null;
    }

    [On<Events.Spawned>]
    void Listed()
    {
        Line.Enqueue(A);
        while (Line.Count > 0) AddChild(Line.Dequeue().Instantiate<Unit>());
        Names["a"] = B;
        foreach (var pair in Names) AddChild(pair.Value.Instantiate<Unit>());
        foreach (var (name, one) in Names)
            if (name != "") AddChild(one.Instantiate<Unit>());
        foreach (var one in Names.Values) AddChild(one.Instantiate<Unit>());
        var several = new List<PackedScene> { A, B, Coin };
        AddChild(several[Level % 3].Instantiate<Unit>());
        var byName = new Dictionary<string, PackedScene> { ["a"] = A, ["b"] = B };
        if (byName.TryGetValue("a", out var named)) AddChild(named.Instantiate<Unit>());
        Drops.Add(new Drop { What = A, Weight = 2 });
        var drop = Drops.First(d => d.Weight > 1);
        AddChild(drop.What.Instantiate<Unit>());
        foreach (var wave in Waves)
        {
            if (wave == null || Muzzle == null) continue;
            var unit = wave.Instantiate<Unit>();
            unit.Hp = 4;
            GetParent().AddChild(unit);
            unit.GlobalPosition = Muzzle.GlobalPosition;
            unit.GlobalRotation = Muzzle.GlobalRotation;
        }
        AddChild(Waves[GD.RandRange(0, Waves.Length - 1)].Instantiate<Unit>());
        var units = new List<Unit>();
        for (int i = 0; i < 3; i++) units.Add(A.Instantiate<Unit>());
        foreach (var unit in units)
        {
            AddChild(unit);
            unit.Position = Vector3.Up;
        }
    }

    [On<Events.Spawned>]
    void Tuples()
    {
        var options = new[] { (Scene: A, Weight: 1), (Scene: B, Weight: 3) };
        AddChild(options[Level].Scene.Instantiate<Unit>());
        foreach (var (scene, weight) in options)
            if (weight > 1) AddChild(scene.Instantiate<Unit>());
        var picked = options[1].Scene;
        AddChild(picked.Instantiate<Unit>());
        var (one, count) = Roll();
        for (int i = 0; i < count; i++) AddChild(one.Instantiate<Unit>());
    }

    (PackedScene, int) Roll() => Level > 2 ? (A, 1) : (GD.Load<PackedScene>("res://pickups/coin-2.tscn"), 2);

    [Command, WithOwnership]
    public void Buy(int which)
    {
        void Give(PackedScene scene, int hp)
        {
            var unit = scene.Instantiate<Unit>();
            unit.Hp = hp;
            AddChild(unit);
        }
        Give(which == 1 ? A : B, 2);
        Unit a = A.Instantiate<Unit>(), b = B.Instantiate<Unit>();
        AddChild(a);
        a.AddChild(b);
        a.Target = b;
        if (a.Gun == null) return;
        a.Gun.AddChild(C.Instantiate<Unit>());
        a.Gun.QueueFree();
        b.QueueFree();
        if (A == B) Level++;
    }

    [Simulate]
    void Kinds()
    {
        var made = CrateScene.Instantiate<Node>();
        if (made is Crate crate) crate.Hp = 5;
        AddChild(made);
        var hurt = CrateScene.Instantiate<IHurt>();
        hurt.Hurt(2);
        AddChild((Node)hurt);
        var body = Fast.Instantiate<RigidBody3D>();
        body.Position = Vector3.Up;
        body.LinearVelocity = Vector3.Right;
        AddChild(body);
    }

    static void Make(PackedScene scene, Node3D under, Vector3 at)
    {
        var unit = scene.Instantiate<Unit>();
        under.AddChild(unit);
        unit.Position = at;
    }

    [Simulate]
    void Statics() => Make(A, this, Vector3.Up);
}
