using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// The public prediction benchmark's arena (PurrNet/unity-netcode-benchmark, prediction/Arena), by the same rules, where
// each player is sent only the actors within `Sight` tiles of its own: what a match that hides what is far costs.
// compiler/tests/e2e/visibility_arena_test.c plays it.
[assembly: Settings(title = "The arena, with sight", maxPlayers = 64)]

namespace PredictionBench
{
    public struct Main : IScene { }

    // What this machine's player commands now, written by the program that plays the match
    [Local]
    public struct Asked : ISingleton
    {
        public int sequence, x, z;
    }

    public struct DriveInput : IInput
    {
        public int sequence, x, z;

        void Sample(in Asked asked)
        {
            sequence = asked.sequence;
            x = asked.x;
            z = asked.z;
        }
    }

    public partial class Arena : SimulatedIdentity
    {
        public static int Tick, Actors, Players, Side, Sight;
        public static bool Opened; // Players who join in one tick are one after another, and don't see what each other spawns

        public List<PlayerID> ready;

        [On<Events.PlayerJoined>]
        static void Open(Events.PlayerJoined joined)
        {
            if (Opened) return;
            Opened = true;
            Spawn(new Arena());
        }

        // Fills the arena once every player said it is here
        [Command]
        public void Ready(int players, int actors, int sight, [Sender] PlayerID sender = default)
        {
            if (Actors > 0 || ready.Contains(sender)) return;
            ready.Add(sender);
            if (ready.Count < players) return;
            Actors = actors;
            Players = players;
            Sight = sight;
            Side = ArenaRules.Side(actors);
            for (var i = 0; i < actors; i++)
            {
                if (i < players) Spawn(new ArenaPawn { index = i }, new Owner { player = ready[i] });
                else Spawn(new ArenaPawn { index = i });
            }
        }
    }
}
