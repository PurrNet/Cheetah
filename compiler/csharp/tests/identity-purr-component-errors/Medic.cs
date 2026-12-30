// The class that a .purr file's component has in the Add Component menu is plain C#'s: simulated code is told what to use
using UnityEngine;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Authoring.Duel;

public class Medic : SimulatedIdentity
{
    public Player target; // expect: PCS0910
    public int healed;

    [Simulate]
    void Tick()
    {
        healed += target.health; // expect: PCS0542
        target.Heal(3); // expect: PCS0548
    }
}
