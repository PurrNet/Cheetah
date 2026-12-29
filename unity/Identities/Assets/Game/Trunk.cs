using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Identities
{
    // What a match can keep or move out of the Attic scene (made by Assets/Editor/AtticSetup.cs; KeptTests.cs plays it):
    // the scene's own object, a prefab placed in the scene and one made from the prefab as a player is, each with a Drawer.
    public class Trunk : SimulatedIdentity
    {
        public int ticks;
        public int number;
        public Drawer drawer;       // Its own, under it in its file
        public Drawer drawerPrefab; // What More puts under it

        [Simulate]
        void Count() => ticks++;

        [Command]
        public void Keep([Sender] PlayerID sender = default) => DontDestroyOnLoad(gameObject);

        [Command]
        public void MoveTo(string scene, [Sender] PlayerID sender = default) =>
            SceneManager.MoveGameObjectToScene(gameObject, SceneManager.GetSceneByName(scene));

        [Command]
        public void More([Sender] PlayerID sender = default)
        {
            var made = Instantiate(drawerPrefab, transform);
            made.number = 100;
        }

        [Command]
        public void Less([Sender] PlayerID sender = default) => Destroy(drawer.gameObject);

        [Command]
        public void TurnOff([Sender] PlayerID sender = default) => gameObject.SetActive(false);

        // Takes what lies in the scene, as a player picks an item up
        [Command]
        public void Take(Lamplet item, [Sender] PlayerID sender = default) => item.transform.SetParent(transform);
    }
}
