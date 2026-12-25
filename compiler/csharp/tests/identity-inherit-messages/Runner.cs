using PurrNet.Cheetah;
using UnityEngine;

public class Runner : Mover
{
    public int awoke, strides;

    protected override void Awake(ref Stamps stamps)
    {
        base.Awake(ref stamps);
        awoke = awakeAt * 10;
    }

    protected override void Update()
    {
        base.Update();
        strides += 2;
    }
}
