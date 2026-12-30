// A class given to an entity later, by AddComponent<T>(): its [On<T>] handler of EarlySpawned runs for an entity made
// with it, and not as the class is given later, for the moments are the entity's. What it
// needs is given where it is added; an event sent to the entity after the add is heard by its [On<T>] handler at the tick's
// end, with it there; and its own methods run from the next tick on. The code that adds it finds it at once
// (compiler/csharp/tests/identity-added-uses).
//
// compiler/tests/e2e/identity_added_run_test.c runs the Purr this lowers to, and holds what each is left with.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Added", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }
public struct Lit : IEvent { public int by; }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Torch(), new Burning { heat = 2 }); // Made with it: its Setup runs
        Spawn(new Torch { number = 1 }); // Given it later
    }
}
