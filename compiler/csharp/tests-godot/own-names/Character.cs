using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "OwnNames", tickRate = 60)]

public struct Main : IScene { }

// A game's own classes, fields, parameters and locals with the names the lowering has for the parts of Godot's nodes:
// the body, the character, the vehicle, the layers, the filter and the kept angles
public partial class Character : SimulatedCharacterBody3D
{
    public int Jumps;
    public float body;
    [Export] public Character Next;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Character());
        Spawn(new Body());
        Spawn(new Vehicle());
    }

    [Simulate]
    void Step()
    {
        float layers = body + 1;
        Velocity = Vector3.Up * layers;
        int filter = 0;
        for (int i = 0; i < 3; i++) filter += i;
        SetCollisionMaskValue(3, true);
        Jumps += filter;
        SetCollisionLayerValue(2, true);
        if (IsOnFloor() && !IsOnWallOnly()) Jumps++;
        MoveAndSlide();
        Push(this, Vector3.Up);
        foreach (var character in FindAll<Character>()) character.Jumps += 1; // expect: PCS0906
        if (Next is Character vehicle) Push(vehicle, vehicle.Velocity); // expect: PCS0906
    }

    // The code's own body, and another's under its name
    void Push(Character body, Vector3 character)
    {
        Velocity += character;
        body.Jumps += GetSlideCollisionCount();
        Position += character * body.body;
    }
}
