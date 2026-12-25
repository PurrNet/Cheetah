using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Ways : SimulatedIdentity
{
    public int hp;

    IEnumerator Wait() { yield return new WaitForSeconds(1); }

    [Simulate]
    void Routine() => StartCoroutine("Wait"); // expect: PCS0915

    [Simulate]
    void Invoked() => Invoke("Routine", 2); // expect: PCS0508

    [Simulate]
    void Children()
    {
        // Whether the search finds the objects that are off, worked out while the game runs
        if (GetComponentInChildren<Body>(hp > 0) != null) hp += 1; // expect: PCS0538
    }

    [Simulate]
    void Clone(Body body) => Instantiate(body); // expect: PCS0523
}
