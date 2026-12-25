using PurrNet.Cheetah;
using UnityEngine;

// A director that spawns as its settings' curve says over a wave's minute, each tick six seconds of it, and tints as
// their gradient says
public class WaveDirector : SimulatedIdentity
{
    public WaveSettings settings;
    public GameObject enemy;            // What it spawns
    public Leg leg;
    public AnimationCurve[] steps;      // A list of curves, each the Inspector's
    public float elapsed, spawns, due, high, stepped;
    public int spawned;
    public Color color;

    [Simulate]
    void Direct()
    {
        elapsed += 6f;
        spawns = settings.spawnsPerSecond.Evaluate(elapsed / 60f);
        due += spawns * 0.1f;
        while (due >= 1)
        {
            Instantiate(enemy, transform.position, Quaternion.identity);
            due -= 1;
            spawned++;
        }
        color = settings.tint.Evaluate(elapsed / 60f);
        high = leg.height.Evaluate(elapsed / 60f * leg.length);
        stepped = 0;
        foreach (var step in steps)
            stepped += step.Evaluate(elapsed / 60f);
    }
}
