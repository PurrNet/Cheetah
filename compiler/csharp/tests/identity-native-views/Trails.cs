// A static [View, Native] goes through the boids itself, once a frame: `.Parallel()` at once, a plain foreach in
// order. In this machine's code a row's [Local] fields are changed where they are, through a `mut` binding of the
// query; a list ([Local] List<float> points) is changed in order alone, and a row whose [Local] fields hold one is
// handed whole to no method at once (purrc's check_step_write).
using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public class Trails : SimulatedIdentity
{
    public int length = 8;
    [Local] public List<float> points = new List<float>();
    [Local] public float drift;

    [View, Native]
    static void Grow()
    {
        foreach (var trails in FindAll<Trails>())
        {
            trails.points.Add(trails.drift);
            if (trails.points.Count > trails.length) trails.points.RemoveAt(0);
        }
    }

    [View, Native]
    static void Wander()
    {
        foreach (var trails in FindAll<Trails>().Parallel()) trails.drift += 0.5f;
    }
}
