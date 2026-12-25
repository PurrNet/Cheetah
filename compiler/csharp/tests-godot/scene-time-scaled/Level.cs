using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "SceneTimeScaled", tickRate = 60)]

public struct Main : IScene { }

// Match.TimeSinceLevelLoad where the match sets a time scale: the read takes the time the
// change kept from the match's scaled time now
public partial class Level : SimulatedIdentity
{
    public float Since;

    [Simulate]
    void Tick() => Since = Match.TimeSinceLevelLoad;

    [Command]
    public void Slow([Sender] PlayerID sender = default) => Match.TimeScale = 0.5f;

    [Command]
    public void Restart([Sender] PlayerID sender = default) => GetTree().ReloadCurrentScene();

    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned e) => Spawn(new Level());
}
