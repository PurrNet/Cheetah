// Where a helper with no mark is wrong: in it where it changes the match and uses Godot's objects both, at the call
// where the simulation calls one that uses Godot's objects, and at the call where this machine's code calls one that
// changes the match. One mistake is said once.
using System.Collections.Generic;
using System.Linq;
using Godot;
using PurrNet.Cheetah;

public partial class Cannon : SimulatedIdentity
{
    [Export] public int Ammo = 5;
    [Export] public Label Shown;
    [Export] public BaseButton Filler;
    [Export] public Cannon Beside;
    [Export] public List<Cannon> All = new();
    public List<Entity> Seen = new();

    // ---- The simulation calls one of Godot's: at the call ----

    [Simulate]
    void Tick()
    {
        Flash(); // expect: PCS0548
        Deep(); // expect: PCS0548
        Lights.On(Shown); // expect: PCS0548
        Ammo = Read(); // expect: PCS0542
        if (Mine()) Ammo = 2; // expect: PCS0542
        Mixed();
        Half(this);
        Strikes(Beside);
        Shot(this, Beside);
    }

    void Flash() => Shown.Text = "Fire";
    void Deep() => Deeper();
    void Deeper() => Flash();
    int Read() => Shown.Text.Length;
    bool Mine() => IsOwner;

    // ---- Both in one: in it, called or not ----

    void Mixed()
    {
        Ammo -= 1;
        Shown.Text = "Spent"; // expect: PCS0548
    }

    static void Half(Cannon cannon)
    {
        cannon.Ammo = 1;
        cannon.Shown.Text = "Half"; // expect: PCS0548
    }

    void Unused()
    {
        Position = Vector3.Zero;
        Flash(); // expect: PCS0548
    }

    // ---- This machine's code calls one of the simulation's: at the call, or where it names it ----

    public override void _Ready()
    {
        Filler.Pressed += Refill; // expect: PCS0506
        Filler.Pressed += () => Refill(); // expect: PCS0506
        Filler.Pressed += Flash;
    }

    public override void _ExitTree()
    {
        Filler.Pressed -= Refill;
        Ammo = 0; // expect: PCS0506
    }

    public override void _Process(double delta)
    {
        Refill(); // expect: PCS0506
        Jump(); // expect: PCS0506
        Strikes(Beside); // expect: PCS0506
        Shot(this, Beside); // expect: PCS0506
        if (Same(this, Beside) || Watched(this, Beside)) Flash();
    }

    [View] void Showing() => Refill(); // expect: PCS0506

    void Refill() => Ammo = 5;
    void Jump() => Position += Vector3.Up;

    // What's done to another node's entity changes the match too, also further down: none of it in a query's test. One
    // that's only compared or looked for is fine everywhere
    static bool Struck(Cannon cannon) { cannon.Entity.Send(new Hit()); return true; }
    static bool Strikes(Cannon cannon) => Struck(cannon);
    static bool Shot(Cannon by, Cannon at) { if (by.Entity == at.Entity) return false; at.Shoot(); return true; }
    void Shoot() => Entity.Send(new Hit());
    static bool Same(Cannon one, Cannon two) => one.Entity == two.Entity;
    static bool Watched(Cannon by, Cannon at) => by.Watches(at);
    bool Watches(Cannon other) => Seen.Contains(other.Entity);
    [Simulate] void Counts() => Ammo = All.Count(each => Strikes(each)); // expect: PCS0550
    [Simulate] void Shoots() => Ammo = All.Count(each => Shot(this, each)); // expect: PCS0550
    [Simulate] void Asks() => Ammo = All.Count(each => Same(each, Beside) || Watched(each, Beside)); // expect: PCS0902

    [On<Events.Spawned>]
    void Begin(Events.Spawned e)
    {
        View(() => Refill()); // expect: PCS0543
        View(() => Flash());
    }
}

public struct Hit : IEvent { }

public static class Lights
{
    public static void On(Label label) => label.Visible = true;
}

// A node that isn't simulated is Godot's code, all of it
public partial class Menu : Node
{
    [Export] public Cannon Cannon;
    public void Cheat() => Cannon.Ammo = 99; // expect: PCS0506
    public override void _Ready() => Lights.On(Cannon.Shown);
}
