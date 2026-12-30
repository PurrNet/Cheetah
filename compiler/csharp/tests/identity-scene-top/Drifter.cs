using PurrNet.Cheetah;
using UnityEngine;

// Moves itself where nothing holds it: what is above it is asked with no other object's place read, so it keeps its threads
public class Drifter : SimulatedIdentity
{
    public float speed;

    [Simulate] public void OnTick()
    {
        if (transform.parent == null)
            transform.localPosition += new Vector3(speed, 0f, 0f);
    }
}
