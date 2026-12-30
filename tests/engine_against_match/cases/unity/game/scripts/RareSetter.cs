using PurrNet.Cheetah;
using UnityEngine;

// Writes its Transform in one of the rarer ways
public class RareSetter : SimulatedIdentity
{
    public int way, ticks;
    public Vector3 value = new Vector3(1, 2, 3);
    public Transform other;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (way == 0) transform.up = value;
        if (way == 1) transform.right = value;
        if (way == 2) transform.SetLocalPositionAndRotation(value, Quaternion.Euler(0, 45, 0));
        if (way == 3) transform.LookAt(other);
        if (way == 4) transform.LookAt(value, Vector3.right);
        if (way == 5) transform.Translate(value * 0.1f, other);
        if (way == 6) transform.Rotate(Vector3.up, 5, Space.World);
        if (way == 7) transform.Rotate(0, 5, 0);
        if (way == 8) transform.Translate(0, 0, 0.1f);
    }
}
