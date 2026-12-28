using PurrNet.Cheetah.Unity;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Turret : SimulatedIdentity
{
    public Vector3 target;
    public int shots;

    // system (mut Turret turret, Aim aim, with Owner): across threads
    [Simulate, With<Owner>]
    void OnTick(in Aim aim)
    {
        target = aim.at;
        if (aim.fire) shots++;
        if (aim.reload) shots = 0;
    }
}
