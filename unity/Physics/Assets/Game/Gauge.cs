using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A plain script that reads the simulated ball's PurrRigidbody each frame, as a speedometer on a HUD would, and pushes
    // it when a test says. Each read is the match's body as the frame has it, and the push is left undone, said once
    public class Gauge : MonoBehaviour
    {
        public PurrRigidbody watched;
        public Vector3 speed, at;
        public bool kinematic, asleep, read;
        public float fastest; // The fastest the ball fell, a speed down

        void Update()
        {
            if (watched == null)
                return;
            speed = watched.linearVelocity;
            at = watched.position;
            kinematic = watched.isKinematic;
            asleep = watched.IsSleeping();
            fastest = Mathf.Max(fastest, -speed.y);
            read = true;
        }

        public void Shove()
        {
            watched.AddForce(Vector3.up * 50, ForceMode.Impulse);
        }
    }
}
