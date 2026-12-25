using UnityEngine;

namespace Yard2D
{
    // Decker2D's twin in plain C#, of Unity's own physics.
    public class UnityDecker2D : MonoBehaviour
    {
        public PlatformEffector2D masked, solid, grouped;
        public GameObject riser, climber, slider, scale;
        public BoxCollider2D left, right;
        public PhysicsMaterial2D ice;
        public int ticks, same; // `same`: a one for its ice at tick 2, a ten for one of ice's numbers, a hundred for ice after null
        public Vector3 whole, oneOff, noneSolid, back; // The scale's mass, where its center is, its inertia

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks == 1)
            {
                masked.colliderMask &= ~(1 << 4);
                solid.useOneWay = false;
                grouped.useOneWayGrouping = true;
                slider.GetComponent<Collider2D>().sharedMaterial = ice;
            }
            if (ticks == 20 || ticks == 100)
                riser.GetComponent<Rigidbody2D>().linearVelocity = new Vector2(0, 8);
            if (ticks == 20)
            {
                climber.GetComponent<Rigidbody2D>().linearVelocity = new Vector2(0, 8.5f);
                slider.GetComponent<Rigidbody2D>().linearVelocity = new Vector2(4, 0);
            }
            if (ticks == 2)
            {
                var iced = slider.GetComponent<Collider2D>().sharedMaterial;
                if (iced == ice)
                    same += 1;
                if (iced == new PhysicsMaterial2D { friction = ice.friction, bounciness = ice.bounciness })
                    same += 10;
            }
            if (ticks == 40)
                slider.GetComponent<Collider2D>().sharedMaterial = null;
            if (ticks == 41 && slider.GetComponent<Collider2D>().sharedMaterial == ice)
                same += 100;
            if (ticks == 99)
                solid.useOneWay = true;
            var body = scale.GetComponent<Rigidbody2D>();
            var weight = new Vector3(body.mass, body.worldCenterOfMass.x - body.position.x, body.inertia);
            if (ticks == 19)
                whole = weight;
            if (ticks == 39)
                oneOff = weight;
            if (ticks == 59)
                noneSolid = weight;
            if (ticks == 79)
                back = weight;
            if (ticks == 20)
                right.enabled = false;
            if (ticks == 40)
                left.isTrigger = true;
            if (ticks == 60)
            {
                left.isTrigger = false;
                right.enabled = true;
            }
        }
    }
}
