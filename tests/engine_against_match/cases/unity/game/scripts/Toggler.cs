using PurrNet.Cheetah;
using UnityEngine;

// Turns an object off and on, or its script, or ends it
public class Toggler : SimulatedIdentity
{
    public Life target;
    public int how, ticks;
    public bool there, active, activeSelf;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 10)
        {
            if (how == 0) target.gameObject.SetActive(false);
            if (how == 1) target.enabled = false;
            if (how == 2) Destroy(target.gameObject);
            if (how == 3) Destroy(target.gameObject, 0.2f);
            if (how == 4) Destroy(target);
            if (how == 5) { target.gameObject.SetActive(false); target.gameObject.SetActive(true); }
            if (how == 6) target.transform.parent.gameObject.SetActive(false);
            if (how == 7) target.gameObject.SetActive(true);
        }
        if (ticks == 20)
        {
            if (how == 0) target.gameObject.SetActive(true);
            if (how == 1) target.enabled = true;
            if (how == 6) target.transform.parent.gameObject.SetActive(true);
        }
        there = target != null;
        if (there) { active = target.gameObject.activeInHierarchy; activeSelf = target.gameObject.activeSelf; }
    }
}
