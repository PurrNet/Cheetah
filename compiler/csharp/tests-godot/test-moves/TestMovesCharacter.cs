using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "TestMovesTest", tickRate = 60)]

public struct Main : IScene { }

// A character's moves tried before they're made: a step up over what stops it, by TestMove from over where it is, and
// MoveAndCollide's testOnly (godot/tests/lower/test_moves_character.gd is the same)
public partial class TestMovesCharacter : SimulatedCharacterBody3D
{
    public bool Climbed, Free;
    public float Met;

    // One of each, with no shape of its own, which meets nothing
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new TestMoves3D());
        Spawn(new TestMovesCharacter());
    }

    [Simulate]
    void Step()
    {
        var way = Vector3.Right * 2f;
        Climbed = TestMove(GlobalTransform, way) && !TestMove(GlobalTransform.Translated(Vector3.Up), way);
        var hit = MoveAndCollide(way, true);
        if (hit != null) Met = hit.GetTravel().X;
        Free = !TestMove(GlobalTransform, Vector3.Left);
    }
}
