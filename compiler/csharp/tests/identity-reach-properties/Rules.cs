// Properties with code that reach what a method reaches, read where a method would read them:
// `IsDepleted`
// and `HasRoom` of a Node, read in a static helper and through references by a Gatherer whose [Simulate] method is an
// override (code first known once a component is written), and an AuraWeapon's `CurrentRadius` and `Reach`, which read
// `level`, a field of `WeaponBase`, the class it derives from, on its own entity and, for `Reach`, through a Watcher's
// reference. compiler/tests/e2e/identity_reach_properties_test.c runs it, tick by tick, beside a model of what C# does.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Properties that reach", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Node { amount = 10 });
        Spawn(new Node { amount = 7, maxHarvesters = 1 });
        Spawn(new Gatherer());
        var aura = Spawn(new AuraWeapon()).GetComponent<AuraWeapon>();
        Spawn(new Watcher { aura = aura });
    }
}
