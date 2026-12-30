using PurrNet.Cheetah;
using UnityEngine;

// Unity runs a new object's Awake inside its Instantiate, and here it runs as the tick ends: what the maker's lines ask
// of a field it sets is said (PCS0912). A body it only ever keeps is the object's own, and is there at once
public partial class Bullet : SimulatedIdentity
{
    PurrRigidbody body;
    public int health;
    public int maxHealth = 5;
    public int spin;

    [On<Events.EarlySpawned>]
    void Awake()
    {
        body = GetComponent<PurrRigidbody>();
        health = maxHealth; // expect: PCS0912
        spin = 3; // expect: PCS0912
    }

    public void Launch(Vector3 v) => body.linearVelocity = v;

    public void Hit(int by)
    {
        health -= by;
        Check();
    }

    void Check()
    {
        if (health < -100) Destroy(gameObject);
    }
}
