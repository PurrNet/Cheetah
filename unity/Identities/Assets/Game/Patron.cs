using PurrNet;
using PurrNet.Cheetah;

namespace Identities
{
    // A player's own object, which the Patrons scene's Clerk makes: found by its owner (PlayerObjectsTests.cs)
    public class Patron : SimulatedPlayerIdentity<Patron>
    {
        public int number;
        public int coins;

        [Command]
        public void Hand(PlayerID to, [Sender] Patron from = null)
        {
            if (from == this) GiveOwnership(to);
        }

        [Command]
        public void Sleep([Sender] Patron from = null) => from.gameObject.SetActive(false);

        [Command]
        public void Leave([Sender] Patron from = null) => Destroy(gameObject);
    }
}
