// A wheel's own object: as the match starts it goes under its car and hands the car its wheel, as a scene made in code
// does (a baked one has the references its Inspector was given).

using PurrNet.Cheetah;
using UnityEngine;

public class Corner : SimulatedIdentity
{
    public Driver car;
    public int at;
    public bool hung;

    [On<Events.EarlySpawned>]
    void Hang()
    {
        if (car == null)
            return;
        transform.SetParent(car.transform, false);
        car.Fit(at, GetComponent<PurrWheelCollider>());
        hung = true;
    }
}
