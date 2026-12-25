// Lists of references to entities of other classes, and of an interface, as Unity's side is told of them
// (identity-interface-lists.identities.expected): each list its own shape, by what it holds, though each is a
// List<Entity> in Purr; and a field and a list of the interface, which Unity doesn't save, each with the field the
// post-processor saves it in (`saved`). The Inspector sets them; nothing here sets or reads them but a count.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Interface lists", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public interface IHowl
{
    void Howl();
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Pack());
        Spawn(new Den());
    }
}
