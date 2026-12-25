// The identities project's game: a few simulated classes, a prefab the simulation spawns, a scene of placed objects, a
// reference from one entity to another, and commands. The package's tests play it in Unity (Assets/Tests), and
// nothing here is drawn: its GameObjects are empty but for these classes.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Identities", maxPlayers = 1)]

// No scene is declared here for a match to start in: a project that declares none starts in one purr declares for
// it (Library/Purr/Main.purr), which loads Unity's (Build Settings' first, or those the editor has open). A game
// that starts with something of its own declares `public struct Main : IScene { }` and has that.

namespace Identities
{
    // A launcher fired: a ball of the Ball prefab is made where it is, flying out (Spawning.purr)
    public struct Launched : IEvent
    {
        public Entity launcher;
        public Vector3 from;
        public Vector3 velocity;
    }
}
