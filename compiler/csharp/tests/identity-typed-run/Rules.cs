using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Typed references, run", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var real = Spawn(new Enemy { health = 9 }, new Body { mass = 10 });
        var fake = Spawn(new Body { mass = 20 });
        var gone = Spawn(new Enemy { health = 7, leaves = 3 }, new Body { mass = 30 });
        Spawn(new Probe
        {
            real = real.GetComponent<Enemy>(),
            fake = fake.GetComponent<Enemy>(),
            gone = gone.GetComponent<Enemy>(),
            whatever = fake.GetComponent<Body>().gameObject,
        });
    }
}
