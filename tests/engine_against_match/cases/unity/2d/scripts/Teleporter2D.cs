using PurrNet.Cheetah;
using UnityEngine;

// Puts its body elsewhere at `when`: 0 by transform.position, 1 by the body's position, 2 by MovePosition, 3 by the body's rotation too
public class Teleporter2D : SimulatedIdentity
{
    public Vector2 to;
    public int when = 25, how, ticks;
    public Vector3 told;
    public Vector2 bodyAt;
    PurrRigidbody2D body;

    void Awake() { body = GetComponent<PurrRigidbody2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when)
        {
            if (how == 0) transform.position = to;
            else if (how == 1) body.position = to;
            else if (how == 2) body.MovePosition(to);
            else { body.position = to; body.rotation = 45; }
        }
        told = transform.position;
        bodyAt = body.position;
    }
}
