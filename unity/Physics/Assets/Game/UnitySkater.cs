using UnityEngine;

namespace Yard
{
    // Skater's twin on the Follows scene's object that UnityOnlyPhysics keeps Unity's: the same moves and the same rays,
    // by Unity's own physics. Plain C#, which Unity runs: no simulated class.
    public class UnitySkater : MonoBehaviour
    {
        public Transform blade, wall;
        public int ticks, met;

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks == Skater.Moves)
            {
                blade.localPosition = new Vector3(0, 0, 3);
                blade.localRotation = Quaternion.Euler(0, 90, 0);
                wall.position += new Vector3(0, 0, 5);
            }
            if (ticks == Skater.Asks)
                met = Met(0, 3, 1) + Met(0.8f, 3, 2) + Met(0, 3.8f, 4) + Met(0, 1, 8) + Met(5, 5, 16) + Met(5, 0, 32);
        }

        int Met(float x, float z, int bit) => Physics.Raycast(transform.position + new Vector3(x, 5, z), Vector3.down, 10) ? bit : 0;
    }
}
