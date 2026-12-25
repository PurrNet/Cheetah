// A Rigidbody asked of the object's own GetComponent where it's used. Kick pushes it along x at once by `by` (a 4
// kilogram puck: `by` / 4 meters a second), and changes nothing of the Puck's own fields.

using PurrNet.Cheetah;
using UnityEngine;

public class Puck : SimulatedIdentity, IKickable
{
    public void Kick(float by) => GetComponent<PurrRigidbody>().AddForce(Vector3.right * by, ForceMode.Impulse);
}
