// Unity's messages under their own names: what is marked is the simulation's, and Unity must find none of it to
// call; what is unmarked is plain C#, which Unity goes on calling by its name.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Messaged
{
    public class Walker : SimulatedIdentity
    {
        public int woke, started, ticks, steps, grown;
        [Local] public int frames, shown, called;

        [On<Events.EarlySpawned>]
        void Awake() => woke += 1;

        [On<Events.Enabled>]
        void OnEnable() => woke += 1;

        [On<Events.Spawned>]
        void Start() => started += 1;

        [Simulate]
        void Update() => ticks += 1;

        [Simulate]
        void FixedUpdate() => steps += 1;

        [On<Events.Disabled>]
        void OnDisable() => woke -= 1;

        [On<Events.Destroyed>]
        void OnDestroy() => woke -= 1;

        // Any other name the simulation runs is renamed with them: no list of Unity's messages is kept
        [Simulate]
        void Tick() => ticks += 1;

        [View]
        void Show() => shown = ticks;

        // A handler that waits: the compiler's own class for its steps is named after the method as it was written
        [On<Events.EarlySpawned>]
        async PurrTask Grow(Events.EarlySpawned spawned)
        {
            await Wait.Ticks(2);
            grown = ticks;
        }

        // Plain C#: Unity's to call, under its own name, and it reads what the simulation counts
        void LateUpdate()
        {
            frames = ticks + started;
            called += 1;
        }

        // A command is what plain C# calls: it keeps its name
        [Command]
        void Poke([Sender] PlayerID sender = default) => ticks = 0;

        // ...and so does a method nothing marks
        public int Count() => ticks;
    }

    // A Start that is a coroutine. Unity runs an `IEnumerator Start()` it finds as a coroutine of its own, so this one
    // above all must not be found: it is the match's, and waits in the match's time. What it starts is kept in a
    // field no plain C# is shown (Purr's handle of a task).
    public class Sleeper : SimulatedIdentity
    {
        public int woke;
        Coroutine napping;

        [On<Events.Spawned>]
        System.Collections.IEnumerator Start()
        {
            yield return new WaitForSeconds(1);
            woke += 1;
            napping = StartCoroutine(Nap());
        }

        System.Collections.IEnumerator Nap()
        {
            yield return null;
            woke += 1;
        }
    }

    // Unity's touch messages, marked: the simulation sends them, so Unity must find none to call, whatever they are
    // handed. An unmarked one is Unity's, which it never sends a simulated body, and keeps its name
    public class Toucher : SimulatedIdentity
    {
        public int touched, parted;

        [On<Events.Touched>]
        void OnTriggerEnter(Collider other) => touched += 1;

        [On<Events.Parted>]
        void OnCollisionExit(Collision collision) => parted += 1;

        void OnCollisionStay(Collision collision) => touched += 0;
    }

    // A script that is no simulated class is none of the post-processor's: its Update is Unity's
    public class Bystander : MonoBehaviour
    {
        public int updates;

        void Update() => updates += 1;

        void Start() => updates = 0;
    }

    // Static systems, in a class Unity sends no message: left as they are
    public static class Systems
    {
        [Simulate]
        static void Update(ref Counter counter) => counter.value += 1;
    }

    public struct Counter : IComponent
    {
        public int value;
    }
}
