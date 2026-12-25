using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A walker on the package's PurrCharacterController, on an object twice the size (the Controller scene): it falls a
    // meter to the floor, walks into the wall, and changes its controller's settings, its size and its switches at the
    // ticks below. It keeps what its last Move left, which plain C# must read the same through the component
    // (Assets/Tests/Play/ControllerTests.cs).
    public class Pacer : SimulatedIdentity
    {
        public const int Crouches = 120, TurnsOff = 160;

        public int steps;
        public bool grounded;
        public int touched;
        public Vector3 velocity;
        [Local] public int seen;             // Frames its [View] was handed the controller in, and what that said last
        [Local] public CollisionFlags hit;
        [Local] public bool kept;            // ...and whether the field that OnEarlySpawned gives is that one to it
        PurrCharacterController controller;

        [On<Events.EarlySpawned>]
        void OnEarlySpawned()
        {
            controller = GetComponent<PurrCharacterController>();
        }

        [Simulate] public void OnTick()
        {
            steps += 1;
            if (steps == Crouches)
            {
                controller.slopeLimit = 30;
                controller.stepOffset = 0.1f;
                controller.skinWidth = 0.05f;
                controller.minMoveDistance = 0.002f;
                controller.detectCollisions = false;
                controller.height *= 0.5f; // The object's own sizes, as Unity's: 2 meters and a meter in the world
                controller.radius = 0.25f;
                controller.center = new Vector3(0, controller.height / 2, 0);
            }
            if (steps == TurnsOff) controller.enabled = false;
            controller.Move(new Vector3(0, -3, -2) * Match.deltaTime);
            grounded = controller.isGrounded;
            touched = (int)controller.collisionFlags;
            velocity = controller.velocity;
        }

        [View]
        void Show(PurrCharacterController controller)
        {
            seen += 1;
            hit = controller.collisionFlags;
            kept = this.controller == controller;
        }
    }

    public static class Paces
    {
        public static System.Action<PurrCharacterController> onEach;

        [View]
        static void Each(PurrCharacterController controller) => onEach?.Invoke(controller);
    }
}
