// The fixture's players: a simulated PlayerID is the player's place in the match, and plain
// C# has PurrNet's PlayerID of it. A fill hands a field, a list's element and a struct's field the PurrNet player of
// each place, and a write of a [Local] field and a command's value send the place of the PurrNet player.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Fixture
{
    public struct Turn
    {
        public PlayerID player;
        public int round;
    }

    public class Seat : SimulatedIdentity
    {
        public PlayerID player;
        public List<PlayerID> waiting;
        public Turn turn;
        public int given;
        [Local] public PlayerID watched;
        [Local] public int seen;

        // Plain C#: PurrNet's own id of each player, which the simulation doesn't keep, and a [Local] field written
        // with a player
        void Update()
        {
            seen = (int)player.id.value;
            if (waiting != null)
            {
                foreach (var one in waiting) seen += (int)one.id.value;
            }
            watched = turn.player;
        }

        // A player as a command's value: its place is sent
        [Command]
        public void Give(PlayerID to, int count, [Sender] PlayerID sender = default)
        {
            given += count;
        }
    }
}
