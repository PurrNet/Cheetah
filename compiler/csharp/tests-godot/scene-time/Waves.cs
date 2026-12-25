using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "SceneTime", tickRate = 60)]

public struct Main : IScene { }

// The match's time since it last changed scene (Match.TimeSinceLevelLoad): read in a tick
// and in a helper it calls, both handed what the bake's Godot.Levels keeps; the scene again starts it from 0
public partial class Waves : SimulatedIdentity
{
    public int Wave = 1;
    public float Since;

    [Simulate]
    void Tick()
    {
        Since = TimeSinceLevelLoad;
        Wave = 1 + WaveOf();
    }

    int WaveOf() => (int)(Match.TimeSinceLevelLoad / 30f);

    [Command]
    public void Restart([Sender] PlayerID sender = default) => GetTree().ReloadCurrentScene();

    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned e) => Spawn(new Waves());
}
