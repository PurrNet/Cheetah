// The transports' tests (unity/tests/transports.mjs) add this to the identities project's game: players in game C#.
// A PlayerID is PurrNet's own type, and the match keeps one as the player's place in it:
// a command's sender and a player a command is handed are kept in a singleton of the match, which plain C# on every
// machine reads back as the PurrNet players they are (the test of PurrNet's components on simulated objects,
// ManagerIdentitiesTests.cs).
using PurrNet;
using PurrNet.Cheetah;

namespace Identities
{
    public struct Seats : ISingleton
    {
        public PlayerID taken; // Who sent Take last
        public PlayerID given; // Whom Give named last
        public int takes;
    }

    public static class Seating
    {
        [Command]
        public static void Take(ref Seats seats, [Sender] PlayerID sender = default)
        {
            seats.taken = sender;
            seats.takes++;
        }

        [Command]
        public static void Give(PlayerID to, ref Seats seats, [Sender] PlayerID sender = default) => seats.given = to;
    }
}
