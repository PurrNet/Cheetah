using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Stays in the Office scene: makes a Foyer there while the match goes on
    public class Bursar : SimulatedIdentity
    {
        public Foyer foyerPrefab;

        [Command]
        public void Open(int number, [Sender] PlayerID sender = default) => Instantiate(foyerPrefab, new Vector3(number, 0, 0), Quaternion.identity);
    }
}
