using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// The spawner and the class on the scene's root in one namespace: what the Inspector sets on the root comes from a function
// outside it
public partial class Spawner : SimulatedIdentity
{
    [Export] public PackedScene ProjectileScene;
    public bool Done;

    [On<Events.EarlySpawned>, With<Main>]
    static void Init(Events.EarlySpawned e)
    {
        Spawn(new Spawner());
    }

    [Simulate]
    void Fire()
    {
        if (Done) return;
        Done = true;
        var shot = ProjectileScene.Instantiate<Projectile>();
        AddSibling(shot);
        var fast = ProjectileScene.Instantiate<Projectile>();
        fast.Speed = 40f;
        AddSibling(fast);
    }
}
