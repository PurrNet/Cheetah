using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

// Nodes turned off and on by Godot's own `ProcessMode`
public partial class Lantern : SimulatedIdentity
{
    [Export] public Lantern Other;
    [Export] public RigidBody3D Crate;
    [Export] public PackedScene Made;
    public int Ticks;
    public bool Lit;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Lantern());

    [Simulate]
    void Burn()
    {
        Ticks++;
        Lit = CanProcess() && Other.CanProcess();
        if (Other.ProcessMode == Node.ProcessModeEnum.Disabled) Other.ProcessMode = Node.ProcessModeEnum.Inherit;
        Other.ProcessMode = Ticks > 9 ? ProcessModeEnum.Disabled : ProcessModeEnum.Inherit;
        Crate.SetDeferred(Node.PropertyName.ProcessMode, (int)Node.ProcessModeEnum.Disabled);
        if (Ticks == 20)
        {
            ProcessMode = ProcessModeEnum.Disabled;
            Other.Reparent(this); // expect: PCS0938
        }
        if (Ticks == 30)
        {
            var made = Made.Instantiate<Lantern>();
            made.ProcessMode = ProcessModeEnum.Disabled;
            AddChild(made);
        }
        foreach (var one in FindAll<Lantern>())
        {
            var was = one.ProcessMode;
            if (was == ProcessModeEnum.Disabled) Wake(one);
        }
    }

    static void Wake(Lantern one) => one.ProcessMode = ProcessModeEnum.Always;

    [On<Events.Spawned>]
    void Begin() => SetDeferred("process_mode", (int)ProcessModeEnum.Always);
}
