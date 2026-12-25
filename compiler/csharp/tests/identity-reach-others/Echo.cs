using PurrNet.Cheetah;
using UnityEngine;

public class Echo : SimulatedIdentity
{
    public Bell bell;
    public int answered;

    public void Answer(int left)
    {
        answered += 1;
        transform.localPosition += new Vector3(0, 10, 0);
        if (left > 0 && bell != null)
            bell.Ring(left - 1); // expect: PCS0903 PCS0904
    }
}
