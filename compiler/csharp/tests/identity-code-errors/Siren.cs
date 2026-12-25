using PurrNet.Cheetah;
using UnityEngine.Events;

// A publisher with no shown line of its own, whose UnityEvent another class raises (Ringer.cs) and the Inspector wires
// to a simulated method (Guard.Alarm): its part switches Unity's own call of that listener off, so it has to be `partial`
public class Siren : SimulatedIdentity // expect: PCS0540
{
    public UnityEvent onAlarm;
}
