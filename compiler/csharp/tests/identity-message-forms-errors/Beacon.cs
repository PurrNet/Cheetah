using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages marked [On<T>, Local]: this machine's code, which Unity's own message already is. Said in every class,
// one written in parts too, with the mark to take off and never a form (says.expected)
public partial class Beacon : SimulatedIdentity
{
    [Local] public int shown;

    [On<Events.EarlySpawned>, Local]
    void Awake() { shown = 1; } // expect: PCS0584

    [On<Events.Enabled>, Local]
    void OnEnable() { shown += 1; } // expect: PCS0584

    [On<Events.Destroyed>, Local]
    void OnDestroy() { shown = 0; } // expect: PCS0584
}
