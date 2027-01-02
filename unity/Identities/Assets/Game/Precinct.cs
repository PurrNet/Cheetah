using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Spawns a post in the Sirens scene (Assets/Editor/SirensSetup.cs): a Siren and a Warden on its root, and a Siren under
    // it, both wired to the root's own Warden
    public class Precinct : SimulatedIdentity
    {
        public GameObject postPrefab;

        [On<Events.Spawned>]
        void OnSpawned() => Instantiate(postPrefab, new Vector3(5, 0, 0), Quaternion.identity);
    }
}
