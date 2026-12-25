using PurrNet.Cheetah;
using UnityEngine;

public class Barrel : SimulatedIdentity, IHittable
{
    public int struck;

    public void Hit(int n)
    {
        struck += n;
        transform.localPosition += new Vector3(n, 0, 0);
    }
}
