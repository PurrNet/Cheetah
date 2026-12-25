using PurrNet.Cheetah;
using UnityEngine;

// A rotation's angles, read and set: `eulerAngles` gives the angles in degrees about x, y and z that
// `Quaternion.Euler` makes the rotation from, each from 0 up to 360, and setting them makes the rotation.
public class Turret : SimulatedIdentity
{
    public Quaternion rotation = Quaternion.identity;
    public Quaternion made = Quaternion.identity;
    public Quaternion doubled = Quaternion.identity;
    public Vector3 angles, set, own;
    public float yaw, tilt;

    [Simulate]
    void Reads()
    {
        angles = rotation.eulerAngles;
        yaw = rotation.eulerAngles.y;
        // The entity's own rotation's, by either name
        tilt = transform.localRotation.eulerAngles.x;
        own = transform.localEulerAngles;
        if (tilt > 180f) tilt -= 360f;
    }

    [Simulate]
    void Sets()
    {
        made.eulerAngles = set;
        doubled.eulerAngles = set + set;
        var turned = Quaternion.identity;
        turned.eulerAngles = new Vector3(set.x, yaw + 90f, 0f);
        transform.localRotation = turned;
    }
}
