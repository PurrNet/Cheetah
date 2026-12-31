using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A character of the Loops2D scene (Assets/Editor/LoopsSetup2D.cs): it runs right at one speed, and jumps once where
    // it's told to
    public class Runner2D : SimulatedIdentity
    {
        public float speed, jump;
        public bool jumped, overTheTop;
        public float highest;
        public int ticks;

        [Simulate]
        void Run(PurrCharacterController2D controller)
        {
            if (jump > 0 && !jumped && controller.isGrounded)
            {
                controller.velocity += controller.groundNormal * jump;
                jumped = true;
            }
            controller.SimpleMove(speed);
            if (controller.isGrounded && controller.groundNormal.y < -0.9f) overTheTop = true;
            highest = Mathf.Max(highest, transform.position.y);
            ticks++;
        }
    }
}
