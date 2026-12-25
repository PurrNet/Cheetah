using UnityEngine;

namespace Yard2D
{
    // Turner2D's twin on the Turned2D scene's objects that UnityOnlyPhysics keeps Unity's (Assets/Editor/TurnedSetup2D.cs):
    // the same turn at its 100th step, in plain C#, which Unity runs.
    public class UnityTurner2D : MonoBehaviour
    {
        public int ticks;

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks == 100) GetComponent<PlatformEffector2D>().rotationalOffset = 180;
        }
    }
}
