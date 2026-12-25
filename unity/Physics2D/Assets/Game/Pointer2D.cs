using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A body its own code pushes at a point or reads where its weight is centered
    // (PurrRigidbody2D.AddForceAtPosition, GetPointVelocity, GetRelativePointVelocity, centerOfMass, worldCenterOfMass). Each
    // is a box a meter across of a kilogram, with no gravity or damping. `kind` 0: pushed (0, 10) at once half a meter
    // along x from its middle on its 3rd tick; 1: the same as a force; 2: its collider a meter along x from its place,
    // pushed (0, 5) at once at its place; 3: its collider a meter along x from its place, set going 1 m/s along x and
    // turning 90 degrees a second on its 2nd tick; 4: a circle half a meter across 2 meters above its box; 5: its
    // rotation set to 22.5 degrees on its 2nd tick (an angle read back as set). Where its
    // first tick, before any step, finds it (the scene's place, Box2D's PlaceAtSpawn), the speed and spin of
    // its 4th tick, and what its 5th reads of its place's speed and its center of mass, are kept, for plain C# to read. Its twin that UnityOnlyPhysics keeps Unity's does the same in plain C# (Pointing2D).
    public class Pointer2D : SimulatedIdentity
    {
        public int kind;
        public int ticks;
        public Vector2 speed, place, point, relative, center, worldCenter, firstPlace;
        public float spin, angle, firstAngle;

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            var rb = GetComponent<PurrRigidbody2D>();
            if (ticks == 1)
            {
                firstPlace = rb.position;
                firstAngle = rb.rotation;
            }
            if (ticks == 2 && kind == 5)
                rb.rotation = 22.5f;
            if (ticks == 2 && kind == 3)
            {
                rb.linearVelocity = new Vector2(1, 0);
                rb.angularVelocity = 90;
            }
            if (ticks == 3 && kind == 0)
                rb.AddForceAtPosition(new Vector2(0, 10), rb.position + new Vector2(0.5f, 0), ForceMode2D.Impulse);
            if (ticks == 3 && kind == 1)
                rb.AddForceAtPosition(new Vector2(0, 10), rb.position + new Vector2(0.5f, 0));
            if (ticks == 3 && kind == 2)
                rb.AddForceAtPosition(new Vector2(0, 5), rb.position, ForceMode2D.Impulse);
            if (ticks == 4)
            {
                speed = rb.linearVelocity;
                spin = rb.angularVelocity;
            }
            if (ticks == 5)
            {
                place = rb.position;
                angle = rb.rotation;
                point = rb.GetPointVelocity(rb.position);
                relative = rb.GetRelativePointVelocity(Vector2.zero);
                center = rb.centerOfMass;
                worldCenter = rb.worldCenterOfMass;
            }
        }
    }
}
