using UnityEngine;

namespace Yard
{
    // Comer's twin on the Speeds scene's objects that UnityOnlyPhysics keeps Unity's: the same moves, by Unity's own
    // Rigidbody and CharacterController, a step each. Plain C#, which Unity runs: no simulated class.
    public class UnityComer : MonoBehaviour
    {
        public Comes way;
        public int ticks, heard;
        public Vector3 met;
        Rigidbody rb;
        CharacterController controller;

        void Awake()
        {
            rb = GetComponent<Rigidbody>();
            controller = GetComponent<CharacterController>();
        }

        void FixedUpdate()
        {
            ticks += 1;
            if (way == Comes.Walks) controller.Move(Vector3.right * 2 * Time.deltaTime);
            if (ticks == 1 && way == Comes.Thrown) rb.linearVelocity = Vector3.right * 3;
            if (ticks == 1 && (way == Comes.Slowed || way == Comes.Pushed || way == Comes.Follows)) rb.linearVelocity = Vector3.right * 5;
            if (ticks == 6 && way == Comes.Slowed) rb.linearVelocity = Vector3.right;
            if (ticks == 6 && way == Comes.Pushed) rb.AddForce(Vector3.left * 3, ForceMode.Impulse);
            if (way == Comes.Sent || way == Comes.SentFree) rb.MovePosition(rb.position + Vector3.right * 2 * Time.deltaTime);
            if (ticks == 5 && (way == Comes.SentOnce || way == Comes.SentSlower)) rb.MovePosition(rb.position + Vector3.right * 5 * Time.deltaTime);
            if (ticks == 6 && way == Comes.SentSlower) rb.MovePosition(rb.position + Vector3.right * Time.deltaTime);
            if (way == Comes.Turned) rb.MoveRotation(Quaternion.Euler(0, 90 * ticks * Time.deltaTime, 0));
        }

        void OnCollisionEnter(Collision collision)
        {
            heard += 1;
            if (heard > 1) return;
            met = collision.relativeVelocity;
            Debug.Log($"[measured] {name} met at {met:F4} in step {ticks}");
        }
    }
}
