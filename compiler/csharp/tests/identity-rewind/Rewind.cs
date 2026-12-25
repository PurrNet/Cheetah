using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(maxRewind = 0.25f)]

public struct Main : IScene { }

public struct AimInput : IInput
{
    public bool fire;
    public Vector3 aim;

    void Sample(in Devices devices)
    {
        fire = devices.keyboard.space.down;
        aim = Vector3.forward;
    }
}
