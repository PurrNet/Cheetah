using PurrNet.Cheetah;
using UnityEngine;

// Writes its Transform in one of the common ways
public class Setter : SimulatedIdentity
{
    public int way, ticks;
    public Vector3 value = new Vector3(1, 2, 3);
    public Vector3 told;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (way == 0) transform.position = value;
        if (way == 1) transform.localPosition = value;
        if (way == 2) transform.rotation = Quaternion.Euler(value * 20);
        if (way == 3) transform.localRotation = Quaternion.Euler(value * 20);
        if (way == 4) transform.eulerAngles = value * 20;
        if (way == 5) transform.localEulerAngles = value * 20;
        if (way == 6) transform.forward = value;
        if (way == 7) transform.localScale = value;
        if (way == 8) transform.Translate(value * 0.1f);
        if (way == 9) transform.Translate(value * 0.1f, Space.World);
        if (way == 10) transform.Rotate(value);
        if (way == 11) transform.Rotate(value, Space.World);
        if (way == 12) transform.Rotate(Vector3.up, 5);
        if (way == 13) transform.RotateAround(value, Vector3.up, 5);
        if (way == 14) transform.LookAt(value);
        if (way == 15) transform.SetPositionAndRotation(value, Quaternion.Euler(0, 45, 0));
        if (way == 16) transform.position += transform.forward * 0.1f;
        if (way == 17) transform.localPosition += Vector3.forward * 0.1f;
        if (way == 18) transform.rotation = Quaternion.LookRotation(value);
        if (way == 19) transform.rotation *= Quaternion.Euler(0, 5, 0);
        told = transform.position;
    }
}
