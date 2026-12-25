using PurrNet.Cheetah;
using UnityEngine;

public class Safe : Crate
{
    public float weight;

    public override void Shove(float by)
    {
        base.Shove(0);
        transform.localPosition += new Vector3(0, 0, by / weight);
    }
}
