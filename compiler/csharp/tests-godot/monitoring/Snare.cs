using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

// An area's `Monitoring`: its own, another's, that of one with no script, and that of one code makes
public partial class Snare : SimulatedArea3D
{
    [Export] public Snare Other;
    [Export] public Area3D Pit;
    [Export] public PackedScene Scene;
    public int Heard;
    public bool On;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Snare());

    [Simulate]
    void Step()
    {
        if (Monitoring && !Other.Monitoring)
            Heard++;
        Monitoring = Heard < 10;
        SetDeferred(Area3D.PropertyName.Monitoring, Heard < 20);
        SetCollisionMaskValue(2, true);
        On = Monitoring = Heard > 7;
        if (Other == null || Pit == null) // expect: PCS0902
            return;
        Other.Monitoring = !Monitoring;
        Other.SetDeferred("monitoring", false);
        Pit.Monitoring = Heard > 5 || Pit.Monitoring;
        Monitoring &= On;
        Other.Monitoring |= On || Heard > 8;
        Pit.Monitoring ^= true;
        Next().Monitoring |= On;
        foreach (var one in FindAll<Snare>())
            if (one.Heard > 30)
                one.Monitoring = false;
    }

    Snare Next()
    {
        Heard++;
        return Other;
    }

    [Simulate]
    void Make()
    {
        if (Heard != 3)
            return;
        var made = Scene.Instantiate<Snare>();
        made.Monitoring = false;
        GetParent().AddChild(made);
    }
}
