using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Moves only what it spawns, which it keeps in a pool: nothing the build knows of
public class Gun : SimulatedIdentity
{
    public GameObject shot;
    private Queue<GameObject> pool = new Queue<GameObject>();
    private List<GameObject> flying = new List<GameObject>();

    [Simulate]
    void Fire()
    {
        GameObject made = pool.Count > 0 ? pool.Dequeue() : Make();
        made.transform.SetPositionAndRotation(transform.position, transform.rotation); // expect: PCS0903 PCS0938
        flying.Add(made);
        for (int i = 0; i < flying.Count; i++)
            flying[i].transform.position += Vector3.forward; // expect: PCS0903 PCS0938
    }

    GameObject Make()
    {
        var one = Instantiate(shot);
        pool.Enqueue(one);
        return one;
    }
}
