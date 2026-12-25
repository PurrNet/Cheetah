// Unity's directions turned, a rotation's axis, a color's hue and the powers of two: Unity's answers, worked out by the
// match's own math, the same on every machine.

using PurrNet.Cheetah;
using UnityEngine;

public struct Turret : IComponent
{
    public Vector3 facing;
    public Vector3 side;
    public Vector3 up;
    public Vector3 target;
    public Quaternion aim;
    public float angle;
    public Color tint;
    public int size;
    public bool even;
}

public static class Turrets
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Match.Spawn(new Turret { facing = Vector3.forward });

    [Simulate]
    static void Face(ref Turret turret)
    {
        turret.facing = Vector3.RotateTowards(turret.facing, turret.target - turret.side, 2 * Match.deltaTime, 0);
        turret.side = Vector3.Slerp(turret.facing, turret.target, 0.25f);
        turret.side = Vector3.SlerpUnclamped(turret.side, turret.target, turret.angle);
        Vector3.OrthoNormalize(ref turret.facing, ref turret.side);
        Vector3.OrthoNormalize(ref turret.facing, ref turret.side, ref turret.up);
        turret.aim.ToAngleAxis(out turret.angle, out turret.up);
        turret.aim.ToAngleAxis(out var turned, out _);
        turret.angle += turned;
    }

    [Simulate]
    static void Paint(ref Turret turret)
    {
        turret.tint = Color.HSVToRGB(turret.angle, 1, 0.5f);
        turret.tint = Color.HSVToRGB(turret.angle, 1, 2, true);
        Color.RGBToHSV(turret.tint, out float hue, out float saturation, out float value);
        turret.tint = Color.HSVToRGB(hue + 0.5f, saturation, value);
        turret.size = Mathf.NextPowerOfTwo(turret.size) + Mathf.ClosestPowerOfTwo(turret.size);
        turret.even = Mathf.IsPowerOfTwo(turret.size);
    }
}
