using PurrNet.Cheetah;
using UnityEngine;

public class Sprinter : Runner
{
    public int dashed;

    protected override void Start(ref Stamps stamps)
    {
        base.Start(ref stamps);
        dashed = startedAt + awoke;
    }
}
