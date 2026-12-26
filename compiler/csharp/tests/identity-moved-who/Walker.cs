using PurrNet.Cheetah;
using UnityEngine;

// Moves its own object, and turns around by its scale
public class Walker : SimulatedIdentity
{
    [Simulate]
    void Walk()
    {
        transform.position += new Vector3(1, 0, 0);
        if (transform.position.x > 5)
            transform.localScale = new Vector3(-1, 1, 1);
    }
}
