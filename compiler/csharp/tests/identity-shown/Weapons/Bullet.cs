using PurrNet.Cheetah;
using UnityEngine;

public partial class Bullet : SimulatedIdentity
{
    public int speed;
    public int age;
    public TrailRenderer trail;

    [Simulate]
    void Fly()
    {
        age += 1;
        if (age > 6)
        {
            View(() => trail.Clear());
            Destroy(gameObject);
        }
    }
}
