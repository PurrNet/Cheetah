using UnityEngine;

namespace Yard2D
{
    // Dropper2D's twin, on the crate UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, turning the crate's
    // Collider2D off on its `offAt`th fixed step and on again on its `onAt`th, which Unity's own 2D physics drops through
    // its platform and lands on the floor under it.
    public class Dropping2D : MonoBehaviour
    {
        public int offAt = 20, onAt = 60;
        public int steps;

        void FixedUpdate()
        {
            steps += 1;
            if (steps == offAt)
                GetComponent<Collider2D>().enabled = false;
            if (steps == onAt)
                GetComponent<Collider2D>().enabled = true;
        }
    }
}
