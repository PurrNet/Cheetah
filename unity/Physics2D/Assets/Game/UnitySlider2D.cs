using UnityEngine;

namespace Yard2D
{
    // Slider2D's twin in plain C#, of Unity's own colliders.
    public class UnitySlider2D : MonoBehaviour
    {
        public Collider2D under;
        public float speed;
        public bool turnsOff, ignores;
        public int ticks;
        public int enters, exits, stays, gaps, most, zoneEnters, zoneExits, zoneStays;
        public int lastStay = -1;
        public bool touching;

        void FixedUpdate()
        {
            ticks += 1;
            var body = GetComponent<Rigidbody2D>();
            if (speed != 0)
                body.linearVelocity = new Vector2(speed, body.linearVelocity.y);
            if (ticks == 29)
                touching = GetComponent<BoxCollider2D>().IsTouching(under);
            if (ticks != 30)
                return;
            if (turnsOff)
                under.enabled = false;
            if (ignores)
                Physics2D.IgnoreCollision(GetComponent<BoxCollider2D>(), under);
        }

        void OnCollisionEnter2D(Collision2D collision)
        {
            enters += 1;
            if (collision.contactCount > most) most = collision.contactCount;
        }

        void OnCollisionStay2D(Collision2D collision)
        {
            if (stays > 0 && ticks != lastStay + 1) gaps += 1;
            lastStay = ticks;
            stays += 1;
            if (collision.contactCount > most) most = collision.contactCount;
        }

        void OnCollisionExit2D(Collision2D collision) => exits += 1;

        void OnTriggerEnter2D(Collider2D other) => zoneEnters += 1;

        void OnTriggerStay2D(Collider2D other) => zoneStays += 1;

        void OnTriggerExit2D(Collider2D other) => zoneExits += 1;
    }
}
