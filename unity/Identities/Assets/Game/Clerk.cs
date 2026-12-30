using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // In the Patrons scene: gives each player a Patron, and sells to whoever clicks (PlayerObjectsTests.cs)
    public class Clerk : SimulatedIdentity
    {
        public Patron patronPrefab;
        public int sold;
        public int strangers;
        public int patrons; // How many the match found in its last tick
        public Patron last; // Who bought last

        // What a [View] found of this machine's own
        [Local] public int seen;
        [Local] public int mine;

        [On<Events.PlayerJoined>]
        void Joined(Events.PlayerJoined e)
        {
            if (Patron.TryGetPlayer(e.player, out _)) return;
            Make(e.player, 1, 100);
        }

        void Make(PlayerID player, int number, int coins)
        {
            var made = Instantiate(patronPrefab, new Vector3(number, 0, 0), Quaternion.identity);
            made.number = number;
            made.coins = coins;
            made.GiveOwnership(player);
        }

        [Command]
        public void Another(PlayerID player, int number, [Sender] PlayerID sender = default) => Make(player, number, 1000);

        [Command]
        public void Buy(int price, [Sender] Patron buyer = null)
        {
            if (buyer == null)
            {
                strangers++;
                return;
            }
            buyer.coins -= price;
            last = buyer;
            sold++;
        }

        [Simulate]
        void Count() => patrons = Patron.allPlayers.Length;

        [View]
        void Show()
        {
            seen = Patron.allPlayers.Length;
            mine = Patron.TryGetLocal(out var own) ? own.number : 0;
        }
    }
}
