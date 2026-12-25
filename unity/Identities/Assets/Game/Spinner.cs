using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Turns its entity about its own up, `turn` degrees a second
    public class Spinner : SimulatedIdentity
    {
        public float turn = 90;

        // The simulation's handlers of the entity's moments, run as Unity would send an object its Awake, OnEnable
        // and then Start once every Awake of the scene has run; and Unity's Update and FixedUpdate under their own
        // names, marked, which the simulation runs once a tick and Unity itself never calls. Each counts in a field no
        // plain code reads.
        public int woke, enabledAt, started, updates, steps;

        [Simulate]
        void Spin() => transform.Rotate(0, turn * Match.deltaTime, 0);

        [On<Events.EarlySpawned>]
        void OnEarlySpawned(Events.EarlySpawned e) => woke += 1;

        [On<Events.Enabled>]
        void OnEnabled(Events.Enabled e) => enabledAt = woke + 1;

        [On<Events.Spawned>]
        void OnSpawned(Events.Spawned e) => started = enabledAt + 1;

        [Simulate]
        void Update() => updates += 1;

        [Simulate]
        void FixedUpdate() => steps += 1;

        // Local lifecycle handlers for a scene object in Build Settings' first scene (recorded in plain Seen so
        // Spinner's own simulated fields remain unread by plain C# for MatchTests.Messages)
        [On<Events.Spawned>, Local]
        void OnLocalSpawned() => Seen.spinnerLocalSpawned++;

        [On<Events.Spawned>, Local, Verified]
        void OnVerifiedSpawned() => Seen.spinnerVerifiedSpawned++;

        [On<Events.Shown>, Local]
        void OnLocalShown() => Seen.spinnerLocalShown++;
    }
}
