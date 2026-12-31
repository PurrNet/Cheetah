using PurrNet.Cheetah;
using UnityEngine;

// None of them: its places are the world's
public class Walker : SimulatedIdentity
{
    [Simulate] public void OnTick()
    {
        transform.position += Vector3.right;
        transform.SetParent(null);
    }
}
