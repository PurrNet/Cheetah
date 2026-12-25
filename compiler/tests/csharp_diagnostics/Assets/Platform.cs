using PurrNet.Cheetah;
using UnityEngine;

public partial class PlatformEnemy : SimulatedIdentity { public int health; }

public partial class FlyerEnemy : PlatformEnemy
{
    [Simulate] void Tick() => health += 0;
}

public partial class PlatformPlayer : SimulatedIdentity
{
    public float speed;
    PurrRigidbody2D body;

    [Simulate, With<Owner>]
    void Move() => body.linearVelocity = new Vector2(speed, 0);
}
