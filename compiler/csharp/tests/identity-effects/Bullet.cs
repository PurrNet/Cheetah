// ...and a hit's (TopDownShooter/Bullet.cs): dropped where it is made, Unity's to clean up. Its field is one of
// Unity's components, which only an effect is made from (a GameObject's that what it makes is asked nothing of is the
// Inspector's to decide: identity-either).

using PurrNet.Cheetah;
using UnityEngine;

public partial class Bullet : SimulatedIdentity
{
    public ParticleSystem hitEffect;
    public float speed = 2;
    public int hits;

    [Simulate]
    void Fly()
    {
        transform.position += Vector3.right * speed;
        if (transform.position.x >= 6)
            Hit();
    }

    void Hit()
    {
        hits += 1;
        View(() =>
        {
            if (hitEffect != null)
                Instantiate(hitEffect, transform.position, Quaternion.identity);
        });
        Destroy(gameObject);
    }
}
