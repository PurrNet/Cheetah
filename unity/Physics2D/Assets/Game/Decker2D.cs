using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Changes one-way platforms, a crate's material and a body's colliders, as its twin UnityDecker2D does Unity's
    // (Assets/Editor/DecksSetup2D.cs): a platform's Collider Mask without layer 4, Use One Way off and on again, Use One Way
    // Grouping on; a crate of no material given ice, and none again as it slides; and a body's two boxes, one off, then both
    // out, then both back, with what the body weighs after each.
    public class Decker2D : SimulatedIdentity
    {
        public PlatformEffector2D masked, solid, grouped;
        public GameObject riser, climber, slider, scale;
        public BoxCollider2D left, right;
        public PhysicsMaterial2D ice;
        public int ticks, same; // `same`: a one for its ice at tick 2, a ten for one of ice's numbers, a hundred for ice after null
        public Vector3 whole, oneOff, noneSolid, back; // The scale's mass, where its center is, its inertia

        [Simulate]
        void Tick()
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
                riser.GetComponent<PurrRigidbody2D>().linearVelocity = new Vector2(0, 8);
            if (ticks == 20)
            {
                climber.GetComponent<PurrRigidbody2D>().linearVelocity = new Vector2(0, 8.5f);
                slider.GetComponent<PurrRigidbody2D>().linearVelocity = new Vector2(4, 0);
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
            var body = scale.GetComponent<PurrRigidbody2D>();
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
