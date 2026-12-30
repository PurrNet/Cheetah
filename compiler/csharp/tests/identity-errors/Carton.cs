using PurrNet.Cheetah;
using UnityEngine;

// What a function handed a Carton by `ref` can't call on it: a method that reaches more of its object than its fields and
// its entity, which the function isn't handed
public class Carton : SimulatedIdentity
{
    public int weight = 4;

    public void Lift(float by) => transform.localPosition += new Vector3(0, by, 0);

    public void Guard() => GetComponent<Shield>().left++;

    // Its fields and its entity: a function handed a Carton can call this
    public void Drop()
    {
        weight = 0;
        Destroy(gameObject);
    }
}

public static class Porter
{
    public static void Raise(ref Carton carton)
    {
        carton.Lift(1f); // expect: PCS0522
        carton.Guard(); // expect: PCS0522
        carton.Drop();
    }
}
