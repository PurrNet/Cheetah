using PurrNet.Cheetah;
using UnityEngine;

// Changes what its body is as it goes, and back
public class Switcher2D : SimulatedIdentity
{
    public int when = 15, back = 40, ticks;
    public bool kinematic, still, out_, freeze;
    public float mass, drag = -1, falls = -100;
    PurrRigidbody2D body;

    void Awake() { body = GetComponent<PurrRigidbody2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when)
        {
            if (kinematic) body.bodyType = RigidbodyType2D.Kinematic;
            if (still) body.bodyType = RigidbodyType2D.Static;
            if (out_) body.simulated = false;
            if (freeze) body.constraints = RigidbodyConstraints2D.FreezeAll;
            if (mass > 0) body.mass = mass;
            if (drag >= 0) body.linearDamping = drag;
            if (falls > -100) body.gravityScale = falls;
        }
        if (ticks == back)
        {
            if (kinematic || still) body.bodyType = RigidbodyType2D.Dynamic;
            if (out_) body.simulated = true;
            if (freeze) body.constraints = RigidbodyConstraints2D.None;
        }
    }
}
