using UnityEngine;

namespace Yard
{
    // A plain script's OnCollisionEnter on the simulated ball, which Unity's physics never sends it: the simulation's
    // physics moves the ball. The runner says so in the editor's Console as the ball first shows its entity, with
    // what to write instead.
    public class Clink : MonoBehaviour
    {
        public int heard;

        void OnCollisionEnter(Collision collision)
        {
            heard += 1;
        }
    }
}
