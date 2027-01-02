using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Spawns discs in the Made scene (Assets/Editor/MadeSetup.cs) and says what their bodies are on the lines after, by the
    // references it keeps: one held still in the air, one thrown, one pushed, and one flung by its own script. And a doll,
    // whose limb is on a hinge to its prefab's root
    public class Rink : SimulatedIdentity
    {
        public Disc puckPrefab;
        public PurrRigidbody bodyPrefab; // The same prefab, by its body
        public GameObject dollPrefab;
        public PurrRigidbody puck, thrown, pushed, flung;
        public int ticks;
        public float speedAtOnce, flungAtOnce;

        [On<Events.Spawned>]
        void OnSpawned()
        {
            var spawnedPuck = Instantiate(puckPrefab, new Vector3(0, 5, 0), Quaternion.identity);
            puck = spawnedPuck.GetComponent<PurrRigidbody>();
            puck.isKinematic = true;

            var next = Instantiate(puckPrefab, new Vector3(0, 5, 10), Quaternion.identity);
            thrown = next.GetComponent<PurrRigidbody>();
            thrown.useGravity = false;
            thrown.linearVelocity = new Vector3(2, 0, 0);
            speedAtOnce = thrown.linearVelocity.x;

            // At 3 m/s, as its mass is 2
            pushed = Instantiate(puckPrefab, new Vector3(0, 5, 20), Quaternion.identity).GetComponent<PurrRigidbody>();
            pushed.useGravity = false;
            pushed.AddForce(new Vector3(6, 0, 0), ForceMode.Impulse);

            flung = Instantiate(bodyPrefab, new Vector3(0, 5, 30), Quaternion.identity);
            flung.GetComponent<Disc>().Fling(new Vector3(1, 0, 0));
            flungAtOnce = flung.GetComponent<Disc>().Fling(new Vector3(3, 0, 0));

            Instantiate(dollPrefab, new Vector3(0, 5, 40), Quaternion.identity);
        }

        // Stopped after a second
        [Simulate]
        void OnTick()
        {
            ticks += 1;
            if (ticks != 41) return;
            thrown.linearVelocity = Vector3.zero;
            pushed.linearVelocity = Vector3.zero;
            flung.linearVelocity = Vector3.zero;
        }
    }
}
