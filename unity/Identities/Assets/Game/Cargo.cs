using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Identities
{
    // Objects the match moves between its scenes, as a Unity developer writes it (the Dock scene, made by
    // Assets/Editor/DockSetup.cs; MoveScenesTests.cs plays it beside the Bells scene): the scene's own Cargo with its
    // CargoLid under it, and one made from a prefab. Each goes with the scene it is in when the match unloads it.
    public class Cargo : SimulatedIdentity
    {
        public int ticks;
        public Cargo prefab;
        public Cargo spare;

        [Simulate]
        void Count() => ticks++;

        [Command]
        public void MakeSpare([Sender] PlayerID sender = default) => spare = Instantiate(prefab, new Vector3(7, 0, 0), Quaternion.identity);

        // The Cargo and its spare, to the scene by that name: an open one, whatever Build Settings has
        [Command]
        public void Ship(string scene, [Sender] PlayerID sender = default)
        {
            var to = SceneManager.GetSceneByName(scene);
            if (spare != null) SceneManager.MoveGameObjectToScene(spare.gameObject, to);
            SceneManager.MoveGameObjectToScene(gameObject, to);
        }

        // Out of its scene, whatever scene goes (CarriedTests.cs)
        [Command]
        public void Keep([Sender] PlayerID sender = default) => DontDestroyOnLoad(gameObject);

        // Unloads the scene the match is in, the first it had open
        [Command]
        public void CloseScene([Sender] PlayerID sender = default) => SceneManager.UnloadSceneAsync(SceneManager.GetActiveScene());
    }
}
