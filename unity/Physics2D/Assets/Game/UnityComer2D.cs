using UnityEngine;

namespace Yard2D
{
    // Comer2D's twin on the Speeds2D scene's objects that UnityOnlyPhysics keeps Unity's: the same moves, by Unity's own
    // Rigidbody2D, a step each. Plain C#, which Unity runs: no simulated class.
    public class UnityComer2D : MonoBehaviour
    {
        public Comes way;
        public int ticks, heard;
        public Vector2 met;
        Rigidbody2D rb;

        void Awake()
        {
            rb = GetComponent<Rigidbody2D>();
        }

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks == 1 && way == Comes.Thrown) rb.linearVelocity = Vector2.right * 3;
            if (ticks == 1 && (way == Comes.Slowed || way == Comes.Pushed)) rb.linearVelocity = Vector2.right * 5;
            if (ticks == 1 && way == Comes.Spun)
            {
                rb.linearVelocity = Vector2.right;
                rb.angularVelocity = 360;
            }
            if (ticks == 6 && way == Comes.Slowed) rb.linearVelocity = Vector2.right;
            if (ticks == 6 && way == Comes.Pushed) rb.AddForce(Vector2.left * 3 * rb.mass, ForceMode2D.Impulse);
            if (way == Comes.Sent || way == Comes.SentFree) rb.MovePosition(rb.position + Vector2.right * 2 * Time.deltaTime);
            if (ticks == 5 && (way == Comes.SentOnce || way == Comes.SentSlower)) rb.MovePosition(rb.position + Vector2.right * 5 * Time.deltaTime);
            if (ticks == 6 && way == Comes.SentSlower) rb.MovePosition(rb.position + Vector2.right * Time.deltaTime);
            if (way == Comes.Turned) rb.MoveRotation(90 * ticks * Time.deltaTime);
        }

        void OnCollisionEnter2D(Collision2D collision)
        {
            heard += 1;
            if (heard > 1) return;
            met = collision.relativeVelocity;
            Debug.Log($"[measured] {name} met at {met:F4} in step {ticks}");
        }
    }
}
