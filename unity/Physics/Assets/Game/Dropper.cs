using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A placed object that drops rocks when told to: a rock is the Rock prefab, a PurrRigidbody and a SphereCollider and
    // nothing of the game's, made where it's said and falling from there (Dropping.purr)
    //
    // And a pause menu's two buttons and a slow-motion slider, which set the match's own time scale:
    // with them this game is one whose code sets it, so its step is held in a tick with no fixed step. What the two
    // sides of a tick run is counted, Update every tick with the scaled `Match.deltaTime` and FixedUpdate in a tick
    // with the fixed step (TimeScaleTests).
    public class Dropper : SimulatedIdentity
    {
        public int dropped;
        public int updates, fixedUpdates;
        public float frameDelta, fixedDelta;

        [Command]
        public void Drop(Vector3 at, int count, [Sender] PlayerID sender = default)
        {
            dropped += count;
            Match.Send(new Dropped { at = at, count = count });
        }

        [Command]
        public void Pause([Sender] PlayerID sender = default) => Match.timeScale = 0;

        [Command]
        public void Resume([Sender] PlayerID sender = default) => Match.timeScale = 1;

        // A slow-motion slider's value
        [Command]
        public void Slow(float scale, [Sender] PlayerID sender = default) => Match.timeScale = scale;

        [Simulate]
        void Update()
        {
            updates += 1;
            frameDelta = Match.deltaTime;
        }

        [Simulate]
        void FixedUpdate()
        {
            fixedUpdates += 1;
            fixedDelta = Match.deltaTime;
        }
    }

    // Rocks to make, `count` of them from `at` on, in rows of 20
    public struct Dropped : IEvent
    {
        public Vector3 at;
        public int count;
    }
}
