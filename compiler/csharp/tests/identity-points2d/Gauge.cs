// What a Rigidbody2D says of where its weight is centered, read on its third tick, of the world the second's step left:
// how fast its place goes (GetPointVelocity of its position, and GetRelativePointVelocity of the point nothing along
// it in its own frame, the same point), its center of mass in its own frame and in the world's.
//
// - the one made going 1 m/s along x and turning a quarter of a turn a second, its box a meter along x from its place:
//   its center goes (1, pi/2), the speed its place was made with and the turn's of the meter to its center (Box2D
//   keeps a place's speed when its shapes move its center), and its place, a meter behind its center along its own
//   x, that less the turn's of the meter, (sin, -cos) of its angle times pi/2; its center is (1, 0) in its own frame,
//   a meter along its own x;
// - the one of a box on its place and a circle two meters above it: its center is the shapes' areas' (1 and pi/4), 2
//   * (pi/4) / (1 + pi/4) = 0.8798 up from its place, as Unity's 2D has it; nothing turns, so its place goes nowhere.

using PurrNet.Cheetah;
using UnityEngine;

public class Gauge : SimulatedIdentity
{
    public int ticks;
    public Vector2 point, relative, center, worldCenter;

    [Simulate]
    void Read()
    {
        ticks += 1;
        if (ticks != 3)
            return;
        var rb = GetComponent<PurrRigidbody2D>();
        point = rb.GetPointVelocity(rb.position);
        relative = rb.GetRelativePointVelocity(Vector2.zero);
        center = rb.centerOfMass;
        worldCenter = rb.worldCenterOfMass;
    }
}
