using PurrNet.Cheetah;
using UnityEngine;

// What Mathf gives for numbers from -2 up
public class Maths : SimulatedIdentity
{
    public int ticks, round, floor, ceil, cast, power, next, flags;
    public float t;
    public Vector3 steps, angles, wholes, lines, curves, noise, others;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        t = ticks * 0.1f - 2.03f; // (no whole number times 5, where the last bit says which way it's rounded)
        steps = new Vector3(Mathf.SmoothStep(0, 3, t), Mathf.PingPong(t, 1), Mathf.Repeat(t, 1.5f));
        angles = new Vector3(Mathf.DeltaAngle(t * 100, 350), Mathf.LerpAngle(350, 20, t), Mathf.MoveTowardsAngle(t * 100, 90, 20));
        wholes = new Vector3(Mathf.Round(t * 5), Mathf.Floor(t * 5), Mathf.Ceil(t * 5));
        lines = new Vector3(Mathf.InverseLerp(2, 5, t), Mathf.LerpUnclamped(1, 3, t), Mathf.Sign(t));
        curves = new Vector3(Mathf.Atan2(t, 1), Mathf.Pow(Mathf.Abs(t), 1.7f), Mathf.Log(Mathf.Abs(t) + 1));
        noise = new Vector3(Mathf.Sqrt(Mathf.Abs(t)), Mathf.Exp(t), Mathf.Sin(t * 10));
        others = new Vector3(Mathf.Clamp01(t), Mathf.Clamp(t, -1, 1), Mathf.Asin(Mathf.Clamp(t, -1, 1)));
        round = Mathf.RoundToInt(t * 5);
        floor = Mathf.FloorToInt(t * 5);
        ceil = Mathf.CeilToInt(t * 5);
        cast = (int)(t * 5);
        power = Mathf.ClosestPowerOfTwo(ticks);
        next = Mathf.NextPowerOfTwo(ticks);
        flags = (Mathf.Approximately(t, 1) ? 1 : 0) + (Mathf.IsPowerOfTwo(ticks) ? 2 : 0) + (ticks / 3 % 2 == 0 ? 4 : 0) + (-ticks / 3) * 8;
    }
}
