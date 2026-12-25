using PurrNet.Cheetah;
using UnityEngine;

public class Hopper : Walker
{
    public int hops;

    protected override void Update()
    {
        base.Update();
        hops += 1;
    }
}
