using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Body : SimulatedIdentity
{
    public Vector3 velocity;

    [Simulate]
    void Wrap()
    {
        if (transform.position.x > 100) transform.localPosition = Vector3.zero;
    }

    [Command]
    void Stop([Sender] PlayerID sender = default) => velocity = Vector3.zero;

    [Simulate]
    protected virtual void Slow() => velocity *= 0.5f;
}

public class Rider : SimulatedIdentity
{
    public float speed;
    public int laps;
    [Local] public Vector2 shownAt;

    [Simulate]
    void Ride() => GetComponent<Body>().velocity *= speed;

    [Simulate]
    void Leave()
    {
        if (laps > 3) Spawn(new Rider { speed = 2 }, new Body());
    }

    // What a button calls
    [Command]
    public void Boost(float by, [Sender] PlayerID sender = default) => speed += by;

    // After every Update of the frame: marked, the simulation runs it after every Update of the tick
    [Simulate]
    void LateUpdate()
    {
        speed *= 0.99f;
    }

    // A click, which is this machine's
    void OnMouseDown()
    {
        SetLaps(laps - 1);
        shownAt.x = speed;
    }

    [Command]
    void SetLaps(int value, [Sender] PlayerID sender = default) => laps = value;
}
