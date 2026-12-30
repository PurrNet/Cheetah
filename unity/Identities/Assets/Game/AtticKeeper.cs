using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Identities
{
    // In the Attic and the Loft scenes: makes the Trunks no scene has, and opens and closes scenes (Trunk.cs)
    public class AtticKeeper : SimulatedIdentity
    {
        public Trunk trunkPrefab;
        public int ticks;

        [Simulate]
        void Count() => ticks++;

        [Command]
        public void Make(int number, [Sender] PlayerID sender = default)
        {
            var made = Instantiate(trunkPrefab, new Vector3(number, 0, 0), Quaternion.identity);
            made.number = number;
            made.GiveOwnership(sender);
        }

        [Command]
        public void Close(string scene, [Sender] PlayerID sender = default) => SceneManager.UnloadSceneAsync(scene);

        [Command]
        public void Go(string scene, [Sender] PlayerID sender = default) => SceneManager.LoadScene(scene);

        [Command]
        public void Restart([Sender] PlayerID sender = default) => SceneManager.LoadScene(SceneManager.GetActiveScene().buildIndex);
    }
}
