using PurrNet.Cheetah;
using UnityEngine;

public class Enemy : SimulatedIdentity
{
    public int health = 10;
    public Enemy leader;                // A reference set where the entity is made

    [Simulate]
    void Fall()
    {
        if (health <= 0) transform.localPosition += Vector3.down * Match.deltaTime;
    }
}
