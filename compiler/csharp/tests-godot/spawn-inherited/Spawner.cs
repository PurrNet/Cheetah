using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// A scene made as an Enemy may have a Ghost at its root: the line is marked, and the addon, which reads the scene, adds the
// Ghost to it. Nothing extends Ghost, so a line that makes one has no mark
public partial class Spawner : SimulatedIdentity
{
    [Export] public PackedScene EnemyScene;
    [Export] public PackedScene GhostScene;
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
        var first = EnemyScene.Instantiate<Enemy>();
        first.Health = 9;
        AddSibling(first);
        var second = GhostScene.Instantiate<Enemy>();
        AddChild(second);
        var third = GhostScene.Instantiate<Ghost>();
        AddSibling(third);
    }
}
