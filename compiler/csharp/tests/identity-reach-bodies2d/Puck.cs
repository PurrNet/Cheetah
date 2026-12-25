// A Rigidbody2D asked of the object's own GetComponent where it's used. Kick pushes it along x at once by `by` (a 4
// kilogram puck: `by` / 4 meters a second), and changes nothing of the Puck's own fields.

using PurrNet.Cheetah;
using UnityEngine;

public class Puck : SimulatedIdentity, IKickable
{
    public void Kick(float by) => GetComponent<PurrRigidbody2D>().AddForce(Vector2.right * by, ForceMode2D.Impulse);
}
