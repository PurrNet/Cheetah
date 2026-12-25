using PurrNet.Cheetah;
using UnityEngine;

// Event parameter mismatch and invalid tick ordering attributes
public class Lamp : SimulatedIdentity
{
    public float glow;

    [On<Events.Spawned>]
    void Mismatch(Events.Destroyed d) { } // expect: PCS0013

    [Simulate, After<Lamp>]
    void SelfOrder() { glow += 1; } // expect: PCS0519

    [On<Events.Spawned>, After(Stages.Tick)]
    void EventWithStage() { glow = 1; } // expect: PCS0519
}
