using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A skater whose code moves what has a collider and no script of its own, by a field each (the Follows scene): a
    // blade under its body, moved and turned, and a wall with no Rigidbody. Ten ticks on it asks what is where by rays,
    // as its twin on Unity's own physics does (UnitySkater). Then it skates, with a load that has a body of its own under it.
    public class Skater : SimulatedIdentity
    {
        public const int Moves = 10, Asks = 20;

        public Transform blade, wall;
        public PurrRigidbody load;
        public int ticks, met;

        [Simulate]
        void Skate()
        {
            ticks += 1;
            if (ticks == Moves)
            {
                blade.localPosition = new Vector3(0, 0, 3);
                blade.localRotation = Quaternion.Euler(0, 90, 0);
                wall.position += new Vector3(0, 0, 5);
            }
            if (ticks == Asks)
                met = Met(0, 3, 1) + Met(0.8f, 3, 2) + Met(0, 3.8f, 4) + Met(0, 1, 8) + Met(5, 5, 16) + Met(5, 0, 32);
            if (ticks <= Asks) return;
            var step = new Vector3(0, 0, -2 * Match.deltaTime);
            var body = GetComponent<PurrRigidbody>();
            body.MovePosition(body.position + step);
            load.MovePosition(load.position + step);
        }

        // `bit` where a ray down at x and z from the skater meets a collider: its blade's place now (1), its ends along x
        // (2) and z (4), its place before (8), and the wall's place now (16) and before (32)
        int Met(float x, float z, int bit) => Physics.Raycast(transform.position + new Vector3(x, 5, z), Vector3.down, 10) ? bit : 0;
    }
}
