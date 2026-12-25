using PurrNet.Cheetah;
using UnityEngine;

public class Enemy : SimulatedIdentity
{
    public int hp = 10;
    public Enemy leader;

    [Simulate]
    void Tire()
    {
        if (hp > 100) Destroy(gameObject);
    }
}
