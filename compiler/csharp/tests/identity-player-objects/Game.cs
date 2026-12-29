// A player's object by the player who owns it: `[Sender] Player buyer` in a command, `Player.TryGetPlayer` and
// `Player.allPlayers` in any simulated code, and Match's for a class that derives from another (Pet).
//
// compiler/tests/e2e/identity_player_objects_run_test.c runs the Purr this lowers to, and holds what each is left with.

using PurrNet;
using PurrNet.Cheetah;

[assembly: Settings(title = "Player objects", tickRate = 30, maxPlayers = 3)]

public struct Main : IScene { }

public class Game : SimulatedIdentity
{
    public int made;
    public int without; // The players who had no object as they joined

    // The spawner's own guard: a player who has one gets no second
    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined e)
    {
        if (Player.TryGetPlayer(e.player, out _)) return;
        without++;
        Make(e.player, 100);
        var pet = Spawn(new Zoo.Pet { number = made });
        pet.GetComponent<Zoo.Pet>().GiveOwnership(e.player);
    }

    // A second of theirs, made later: the first is the one that is found
    [Command]
    public void Another([Sender] PlayerID sender = default) => Make(sender, 1000);

    void Make(PlayerID player, int coins)
    {
        made++;
        var body = Spawn(new Player { number = made, coins = coins });
        body.GetComponent<Player>().GiveOwnership(player);
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Match.Spawn(new Game());
        Match.Spawn(new Shop());
        Match.Spawn(new Player { number = 9, coins = 5 }); // Nobody's
    }
}
