using PurrNet.Cheetah;
using UnityEngine;

// Makes one of a prefab, reads it on the next line and later, and ends it
public class LifeMaker : SimulatedIdentity
{
    public Life prefab;
    public Log log;
    public Transform under;
    public int ticks, awakesAtOnce = -1, startsAtOnce = -1;
    public string own = "";
    public Vector3 at, size;
    public bool there;
    Life made;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 10)
        {
            if (under != null) made = Instantiate(prefab, under);
            else made = Instantiate(prefab, new Vector3(1, 2, 3), Quaternion.Euler(0, 90, 0));
            awakesAtOnce = made.awakes;
            startsAtOnce = made.starts;
            made.log = log;
        }
        if (ticks == 30) Destroy(made.gameObject);
        there = made != null;
        if (there) { own = made.own; at = made.transform.position; size = made.transform.lossyScale; }
    }
}
