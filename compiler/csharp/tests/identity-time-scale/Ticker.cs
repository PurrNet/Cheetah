// Unity's Update, FixedUpdate and LateUpdate under the match's scale, as Unity runs them under its own (measured):
// Update and LateUpdate every tick, `Match.deltaTime` the tick's length times the scale and
// `Match.time` the scaled time; FixedUpdate only in a tick with the fixed step, its `Match.deltaTime` the step's whole
// length and its `Match.time` the step's. The unscaled clocks go on through a pause.

using PurrNet.Cheetah;
using UnityEngine;

public class Ticker : SimulatedIdentity
{
    public int updates, fixedUpdates, lates;
    public float moved, fixedMoved, delta, fixedDelta, now, fixedNow, lastStep, unscaled, unscaledNow;

    [Simulate]
    void Update()
    {
        updates += 1;
        moved += Match.deltaTime;
        delta = Match.deltaTime;
        now = Match.time;
        lastStep = Match.fixedTime;
        unscaled += Match.unscaledDeltaTime;
        unscaledNow = Match.unscaledTime;
    }

    [Simulate]
    void FixedUpdate()
    {
        fixedUpdates += 1;
        fixedMoved += Match.deltaTime;
        fixedDelta = Match.fixedDeltaTime;
        fixedNow = Match.time;
    }

    [Simulate]
    void LateUpdate() => lates += 1;
}
