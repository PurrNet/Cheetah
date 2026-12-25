// What a class under a class refuses, as a Unity developer would write it. A line ending in an expect comment must
// get that diagnostic, and no other line any: each message says why and what to write instead.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public struct Promoted : IEvent { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        // A Harvester and a Soldier are both Units: one entity would need two
        Spawn(new Harvester(), new Soldier()); // expect: PCS0505
    }
}
