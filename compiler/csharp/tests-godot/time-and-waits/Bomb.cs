using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "TimeAndWaits", tickRate = 60)]

public struct Main : IScene { }
public struct FuseLit : IEvent { }

public partial class Bomb : SimulatedIdentity
{
    public bool Exploded;
    public int TicksWaited;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        var b = Spawn(new Bomb());
        b.Send(new FuseLit());
    }

    [Command]
    public void SlowDown([Sender] PlayerID sender = default)
    {
        Match.TimeScale = 0.5f;
    }

    [On<FuseLit>]
    async PurrTask Burn(FuseLit e)
    {
        await Wait.Seconds(1f);
        await ToSignal(GetTree().CreateTimer(2f), SceneTreeTimer.SignalName.Timeout);
        await ToSignal(GetTree().CreateTimer(2f, ignoreTimeScale: true), SceneTreeTimer.SignalName.Timeout);
        await ToSignal(GetTree(), SceneTree.SignalName.PhysicsFrame);
        TicksWaited = Match.Tick;
        Exploded = true;
    }
}
