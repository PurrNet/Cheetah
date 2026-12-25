using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "CharacterSlowedTest", tickRate = 60)]

public struct Main : IScene { }

// MoveAndCollide in a match whose code slows it, alone, after MoveAndSlide and before it, run by
// compiler/tests/e2e/godot_slowed_moves3d.purr
public partial class SlowedMoves : SimulatedCharacterBody3D
{
    public int How;

    // One with no shape of its own, which meets nothing
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e) => Spawn(new SlowedMoves());

    [Command]
    public void Slow([Sender] PlayerID sender = default) => Match.TimeScale = 0.5f;

    [Simulate]
    void Step()
    {
        Velocity = new Vector3(0f, 60f, 0f);
        if (How == 2) MoveAndSlide();
        MoveAndCollide(new Vector3(120f, 0f, 0f) * Match.DeltaTime);
        if (How == 1) MoveAndSlide();
    }
}
