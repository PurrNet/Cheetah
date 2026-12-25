using PurrNet.Cheetah;
using UnityEngine;

// A class others derive from: a reference to a Crate runs the body of its entity's class
public class Crate : SimulatedIdentity
{
    public int shoved;

    public virtual void Shove(float by)
    {
        shoved += 1;
        transform.localPosition += new Vector3(by, 0, 0);
    }
}
