using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "CharacterContactsTest", tickRate = 60)]

public struct Main : IScene { }

// Every shape a CharacterBody3D's slide touches, by Godot's collision index, and how many MoveAndCollide keeps
public partial class SlideContacts : SimulatedCharacterBody3D
{
    public int Walls;
    public int Most = 3;
    public float Steep;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e) => Spawn(new SlideContacts());

    [Simulate]
    void Step()
    {
        MoveAndSlide();
        for (int i = 0; i < GetSlideCollisionCount(); i++)
        {
            var c = GetSlideCollision(i);
            for (int j = 0; j < c.GetCollisionCount(); j++)
            {
                if (c.GetNormal(j).Y < 0.5f && c.GetCollider(j) is SlideContacts) Walls += 1;
                Steep = Mathf.Max(Steep, c.GetAngle(j, Vector3.Up));
            }
        }
        var hit = MoveAndCollide(Velocity * Match.DeltaTime, maxCollisions: 4);
        if (hit != null && hit.GetCollisionCount() > 1)
            Velocity = Velocity.Slide(hit.GetNormal()).Slide(hit.GetNormal(1));
        var fewer = MoveAndCollide(Velocity * Match.DeltaTime, false, 0.001f, false, Most - 1);
        if (fewer != null) GlobalPosition = fewer.GetPosition(fewer.GetCollisionCount() - 1);
    }
}
