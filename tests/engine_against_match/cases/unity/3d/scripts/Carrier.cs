using PurrNet.Cheetah;
using UnityEngine;

// A kinematic platform there and back by MovePosition, as Unity's page of it does, and MoveRotation
public class Carrier : SimulatedIdentity
{
    public Vector3 way = new Vector3(3, 0, 0), turn;
    public float seconds = 2;
    public float time;
    Vector3 home;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [On<Events.Spawned>]
    void Begin() { home = transform.position; }

    [Simulate]
    void FixedUpdate()
    {
        time += Match.deltaTime;
        body.MovePosition(home + way * Mathf.PingPong(time / seconds, 1));
        if (turn != Vector3.zero) body.MoveRotation(body.rotation * Quaternion.Euler(turn * Match.deltaTime));
    }
}
