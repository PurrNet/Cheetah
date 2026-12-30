using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Goes from point to point of a list, and waits at each
public class Elevator : SimulatedIdentity
{
    public List<Transform> points;
    public float speed = 2, rest = 0.3f, waited;
    public int at;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        if (Vector3.Distance(body.position, points[at].position) < 0.01f)
        {
            waited += Match.deltaTime;
            if (waited < rest) return;
            waited = 0;
            at = (at + 1) % points.Count;
        }
        body.MovePosition(Vector3.MoveTowards(body.position, points[at].position, speed * Match.deltaTime));
    }
}
