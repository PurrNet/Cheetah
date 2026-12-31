using PurrNet.Cheetah;
using UnityEngine;

// Moves a box at a tick, with a ray before and after
public class MoveThenAsk : SimulatedIdentity
{
    public Transform target;
    public int ticks;
    public float before, after;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        before = Physics.Raycast(transform.position, Vector3.right, out RaycastHit hit, 100f) ? hit.distance : -1;
        if (ticks == 20) target.position = new Vector3(3, 0, 0);
        after = Physics.Raycast(transform.position, Vector3.right, out hit, 100f) ? hit.distance : -1;
    }
}
