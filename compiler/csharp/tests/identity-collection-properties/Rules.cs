// A property that hands on a collection of its class as it is:
// `public IReadOnlyList<ItemStack> Slots => slots;`, as an `IEnumerable<T>`, an
// `IReadOnlyCollection<T>`, the list's own type, a `get { return ...; }`, and a dictionary's, a set's and an array's.
// The Inventory uses them itself, the Shopper reads them through a reference, and the Clerk changes the list through
// one. compiler/tests/e2e/identity_collection_properties_test.c runs it, tick by tick, beside a model of what C# does.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Properties that hand on a collection", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var inventory = Spawn(new Inventory()).GetComponent<Inventory>();
        Spawn(new Shopper { inventory = inventory });
        Spawn(new Clerk { inventory = inventory });
    }
}
