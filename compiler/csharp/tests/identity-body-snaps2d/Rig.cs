using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// identity-body-snaps, of a 2D body: its Transform keeps its z
public class Rig : SimulatedIdentity
{
    public Vector2 home;
    PurrRigidbody2D rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody2D>();
    }

    [Command]
    public void Teleport(Vector2 to, float angle, [Sender] PlayerID sender = default)
    {
        rb.linearVelocity = Vector2.zero;
        rb.position = to;
        rb.rotation = angle;
        entity.Snap();
    }

    [Command]
    public void Face(float angle, [Sender] PlayerID sender = default)
    {
        rb.SetRotation(angle);
        entity.Snap();
    }

    [Command]
    public void Nudge(Vector2 by, [Sender] PlayerID sender = default)
    {
        rb.position += by;
    }
}
