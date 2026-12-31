using PurrNet.Cheetah;
using UnityEngine;

// What another entity reads of the gun: the same
public class Watcher : SimulatedIdentity
{
    public Gun gun;
    public Vector3 angles, along, direction;
    public Quaternion facing;

    [Simulate]
    void Watch()
    {
        if (gun == null) return;
        angles = gun.transform.eulerAngles;
        facing = gun.transform.rotation;
        along = gun.transform.right;
        direction = gun.transform.TransformDirection(Vector3.right);
    }
}
