using PurrNet.Cheetah;
using UnityEngine;

// Ends something at a tick: 0 its target destroyed, 1 turned off, 2 its collider turned off, 3 on again after 20 ticks
public class Ender2D : SimulatedIdentity
{
    public GameObject target;
    public int when = 40, how, ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when)
        {
            if (how == 0) Destroy(target);
            else if (how == 1 || how == 3) target.SetActive(false);
            else target.GetComponent<Collider2D>().enabled = false;
        }
        if (how == 3 && ticks == when + 20) target.SetActive(true);
    }
}
