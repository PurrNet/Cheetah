using UnityEngine;

namespace Yard2D
{
    // Catcher2D's twin in plain C#, of Unity's own joint.
    public class UnityCatcher2D : MonoBehaviour
    {
        public int ticks;
        public bool wasOff, caught;

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks == 1) wasOff = !GetComponent<DistanceJoint2D>().enabled;
            if (ticks == 5) GetComponent<DistanceJoint2D>().enabled = true;
            caught = GetComponent<DistanceJoint2D>().enabled;
        }
    }
}
