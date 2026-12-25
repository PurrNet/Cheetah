using PurrNet.Cheetah;
using UnityEngine;

// An [On<T>, Local] of an object's moment under a name of its own: this machine's code as the object turns, made or goes,
// which is Unity's own message, unmarked (says.expected)
public class Signal : SimulatedIdentity
{
    [Local] public int shown;

    [On<Events.Enabled>, Local]
    void Lit(Events.Enabled e) { shown += 1; } // expect: PCS0553

    [On<Events.Disabled>, Local]
    void Dimmed(Events.Disabled e) { shown -= 1; } // expect: PCS0553

    [On<Events.EarlySpawned>, Local]
    void Ready(Events.EarlySpawned e) { shown = 1; } // expect: PCS0553
}
