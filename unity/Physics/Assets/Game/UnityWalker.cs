using UnityEngine;

namespace Yard
{
    // Walker's walk with Unity's own CharacterController, PhysX's, on a twin of the Controller scene's lanes that
    // UnityOnlyPhysics keeps Unity's: the same lines, plain C#, in FixedUpdate at the project's Fixed Timestep, the
    // match's tick. Its axis is the test's (`forward`), as Walker's is the keys the test holds, read raw as the
    // simulation reads Input.GetAxis (PCS0934); and it keeps what Footing keeps of the simulation's walker.
    public class UnityWalker : MonoBehaviour
    {
        public static float forward;

        public float speed = 6, jump = 5, gravity = -20;
        public bool grounded;
        public int landings;
        public float landedAt;
        CharacterController controller;
        float fall;

        void Start()
        {
            controller = GetComponent<CharacterController>();
        }

        void FixedUpdate()
        {
            float delta = Time.fixedDeltaTime;
            if (controller.isGrounded && fall < 0) fall = -2;
            var move = transform.forward * forward;
            controller.Move(move * speed * delta);
            fall += gravity * delta;
            controller.Move(Vector3.up * fall * delta);
            bool now = controller.isGrounded;
            if (now && !grounded)
            {
                landings += 1;
                landedAt = transform.position.z;
            }
            grounded = now;
        }
    }
}
