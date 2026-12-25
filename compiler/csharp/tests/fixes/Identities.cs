using PurrNet.Cheetah;
using UnityEngine;

public class Body : SimulatedIdentity
{
    public Vector3 velocity;

    [Simulate]
    void Wrap()
    {
        if (transform.position.x > 100) transform.position = Vector3.zero;
    }

    [Command]
    void Stop() => velocity = Vector3.zero;

    [Simulate]
    protected virtual void Slow() => velocity *= 0.5f;
}

public class Rider : SimulatedIdentity
{
    public float speed;
    public int laps;
    public Vector2 shownAt;

    [Simulate]
    void Ride() => GetComponent<Body>().velocity *= speed;

    [Simulate]
    void Leave()
    {
        if (laps > 3) Spawn(new Rider { speed = 2 });
    }

    // What a button calls
    public void Boost(float by) => speed += by;

    // After every Update of the frame: marked, the simulation runs it after every Update of the tick
    void LateUpdate()
    {
        speed *= 0.99f;
    }

    // A click, which is this machine's
    void OnMouseDown()
    {
        laps -= 1;
        shownAt.x = speed;
    }
}
