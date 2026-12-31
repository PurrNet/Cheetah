using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // The trigger at the top of a loop in the Loops2D scene: who runs through it goes on along the loop's other half
    public class LoopTop2D : SimulatedIdentity
    {
        public LayerMask leaving;

        [On<Events.Touched2D>]
        void OnTriggerEnter2D(Collider2D other)
        {
            if (other.TryGetComponent(out PurrCharacterController2D controller))
                controller.layerMask = leaving;
        }
    }
}
