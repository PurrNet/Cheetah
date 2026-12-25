using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(maxRewind = 0.25f)]

public struct Main : IScene { }

public struct AimInput2D : IInput
{
    public bool fire;
    public Vector2 aim;

    void Sample(in Devices devices)
    {
        fire = devices.keyboard.space.down;
        aim = Vector2.right;
    }
}
