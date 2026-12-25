using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A Body whose `Take` and `Burn` are its own: a call through a `Body` runs these
public class Armored : Body
{
    public override void Take(int by) => hp -= by / 2;

    public override IEnumerator Burn()
    {
        burns += 100;
        yield return new WaitForSeconds(0.1f);
        burns += 1000;
    }
}
