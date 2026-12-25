using UnityEngine;

namespace Yard
{
    // Shutter's twin in plain C#, of Unity's own colliders.
    public class UnityShutter : MonoBehaviour
    {
        public GameObject wall;
        public Collider second;
        public BoxCollider knob;
        public Collider slab;
        public int ticks;
        public int found;
        public bool shut;

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks == 5)
            {
                knob.enabled = true;
                slab.enabled = true;
            }
            if (ticks == 60)
            {
                second.enabled = false;
                foreach (var each in wall.GetComponentsInChildren<Collider>())
                    if (each.enabled) found += 1;
            }
            if (ticks == 100)
                wall.GetComponent<Collider>().isTrigger = true;
            shut = second.enabled;
        }
    }
}
