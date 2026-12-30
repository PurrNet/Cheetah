using PurrNet.Cheetah;
using UnityEngine;

// A bullet that hurts what it meets and is gone
public class Shot : SimulatedIdentity
{
    public int damage;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        Health health = other.GetComponentInParent<Health>();
        if (health == null) return;
        health.Hurt(damage);
        Destroy(gameObject);
    }
}
