using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Static ticks that move", tickRate = 60)]

public struct Main : IScene { }

// A static [Simulate] method reads and sets where the node it takes is: with no body, a rigid body and a character
public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Sign());
        Spawn(new Crate());
        Spawn(new Walker());
    }

    [Simulate]
    static void MoveSign(Sign sign)
    {
        sign.Seen = sign.GlobalPosition.X + sign.GlobalRotation.Y;
        sign.GlobalPosition = new Vector3(1, 2, 3);
        sign.Position += Vector3.Up;
        sign.Rotation = new Vector3(0, sign.Rotation.Y + 0.5f, 0);
        sign.GlobalRotation = Vector3.Zero;
    }

    [Simulate]
    static void MoveCrate(Crate crate)
    {
        crate.Seen = crate.GlobalPosition.X + crate.GlobalRotation.Y;
        crate.GlobalPosition = new Vector3(1, 2, 3);
        crate.Position += Vector3.Up;
        crate.Rotation = new Vector3(0, crate.Rotation.Y + 0.5f, 0);
        crate.GlobalRotation = Vector3.Zero;
    }

    [Simulate]
    static void MoveWalker(Walker walker)
    {
        walker.Seen = walker.GlobalPosition.X + walker.GlobalRotation.Y;
        walker.GlobalPosition = new Vector3(1, 2, 3);
        walker.Position += Vector3.Up;
        walker.Rotation = new Vector3(0, walker.Rotation.Y + 0.5f, 0);
        walker.GlobalRotation = Vector3.Zero;
    }
}
