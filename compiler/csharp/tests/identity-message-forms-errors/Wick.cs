using PurrNet.Cheetah;
using UnityEngine;

// An `OnEnable` that takes its form's event keeps it (`[On<Events.Enabled>] void OnEnabled(Enabled e)`). One that takes another
// moment's event would be that moment's handler under a name of its own: nothing is said
public class Wick : SimulatedIdentity
{
    public int lit;

    [On<Events.Enabled>]
    void OnEnable(Events.Enabled e) { lit += 1; } // expect: PCS0584

    [On<Events.Destroyed>]
    void OnDisable(Events.Destroyed e) { lit = 0; }
}
