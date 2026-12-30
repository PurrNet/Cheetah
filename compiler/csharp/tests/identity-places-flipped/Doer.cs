using PurrNet.Cheetah;
using UnityEngine;

// Goes under the arm in its first tick and changes its own Transform once in its third, each in a way of its own
public class Doer : SimulatedIdentity
{
    public const int Ways = 20;
    public Holder arm;
    public int way, ticks;

    [Simulate]
    void Do()
    {
        if (arm == null) return;
        ticks += 1;
        if (ticks == 1 && way != 19) transform.SetParent(arm.transform, false);
        if (ticks != 3) return;
        var v = new Vector3(1, 2, 3);
        var turn = Quaternion.Euler(40, -25, 65);
        switch (way)
        {
            case 1: transform.rotation = turn; break;
            case 2: transform.eulerAngles = new Vector3(40, -25, 65); break;
            case 3: transform.SetPositionAndRotation(v, turn); break;
            case 4: transform.rotation *= turn; break;
            case 5: transform.forward = v; break;
            case 6: transform.right = v; break;
            case 7: transform.up = v; break;
            case 8: transform.LookAt(v); break;
            case 9: transform.Translate(v); break;
            case 10: transform.Translate(v, arm.transform); break;
            case 11: transform.Translate(v, Space.World); break;
            case 12: transform.Rotate(40, -25, 65); break;
            case 13: transform.Rotate(40, -25, 65, Space.World); break;
            case 14: transform.Rotate(v, 50); break;
            case 15: transform.Rotate(v, 50, Space.World); break;
            case 16: transform.RotateAround(new Vector3(-1, 0, 2), v, 50); break;
            case 17: transform.position += transform.forward * 2; break;
            case 18: transform.SetParent(null); break;
            case 19: transform.SetParent(arm.transform); break;
        }
    }
}
