using PurrNet.Cheetah;
using UnityEngine;

// Unity's Perlin noise
public class Noise : SimulatedIdentity
{
    public int ticks;
    public float noise;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        noise = Mathf.PerlinNoise(ticks * 0.1f, 0.5f);
    }
}
