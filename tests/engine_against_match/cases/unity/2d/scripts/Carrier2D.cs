using PurrNet.Cheetah;
using UnityEngine;

// A platform there and back by MovePosition, and round by MoveRotation
public class Carrier2D : SimulatedIdentity
{
    public Vector2 way = new Vector2(3, 0);
    public float turn, seconds = 2, time;
    Vector2 home;
    PurrRigidbody2D body;

    void Awake() { body = GetComponent<PurrRigidbody2D>(); }

    [On<Events.Spawned>]
    void Begin() { home = transform.position; }

    [Simulate]
    void FixedUpdate()
    {
        time += Match.deltaTime;
        body.MovePosition(home + way * Mathf.PingPong(time / seconds, 1));
        if (turn != 0) body.MoveRotation(body.rotation + turn * Match.deltaTime);
    }
}
