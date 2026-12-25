using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A plain script that reads a simulated stone's PurrRigidbody each frame, as a speedometer on a HUD would, and
    // pushes it when a test says (the Bodies scene, Assets/Editor/BodiesSetup.cs). The component answers with the
    // match's body as the frame has it, and leaves the push undone, said once. As Gauge
    // does of Unity's Rigidbody, with no post-processor between.
    public class Dial : MonoBehaviour
    {
        // A static view over just a body also reaches Stone, which has no SimulatedIdentity.
        public static System.Action<PurrRigidbody> onBody;

        [View]
        static void ReadBody(PurrRigidbody body) => onBody?.Invoke(body);

        public PurrRigidbody watched;
        public Vector3 speed, at;
        public float mass;
        public bool kinematic, asleep, read;
        public float fastest; // The fastest the stone fell, a speed down

        void Update()
        {
            if (watched == null)
                return;
            speed = watched.linearVelocity;
            at = watched.position;
            mass = watched.mass;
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
