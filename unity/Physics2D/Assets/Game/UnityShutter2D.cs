using UnityEngine;

namespace Yard2D
{
    // Shutter2D's twin in plain C#, of Unity's own colliders.
    public class UnityShutter2D : MonoBehaviour
    {
        public GameObject wall;
        public PolygonCollider2D second;
        public BoxCollider2D knob;
        public Collider2D tiles;
        public PlatformEffector2D ledge;
        public int ticks;
        public int found;
        public bool shut;

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks == 5)
                tiles.enabled = true;
            if (ticks == 60)
            {
                second.enabled = false;
                foreach (var each in wall.GetComponentsInChildren<Collider2D>())
                    if (each.enabled) found += 1;
            }
            if (ticks == 100)
            {
                wall.GetComponent<BoxCollider2D>().isTrigger = true;
                knob.offset = knob.offset - new Vector2(0, 1);
                ledge.rotationalOffset += 180;
            }
            shut = second.enabled;
        }
    }
}
