using PurrNet.Cheetah;
using UnityEngine;

public class Watcher : SimulatedIdentity
{
    public Mark target;
    public Vector3 seen;

    [Simulate]
    void See() => seen = target.transform.position; // expect: PCS0938
}
