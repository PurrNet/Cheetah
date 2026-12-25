// Another object in a Transform field, named only in an override of a [Simulate] method: the simulation runs the
// override where it runs the method it replaces, so the field is the entity

using PurrNet.Cheetah;
using UnityEngine;

public class Walker : SimulatedIdentity
{
    public float speed = 2f;

    [On<Events.Spawned>]
    protected virtual void Start()
    {
    }

    [Simulate]
    protected virtual void Update()
    {
    }

    protected bool MoveTowards(Vector3 to, float near)
    {
        transform.position = Vector3.MoveTowards(transform.position, to, speed * Match.deltaTime); // expect: PCS0900
        return Vector3.Distance(transform.position, to) <= near;
    }

    protected virtual void Arrived()
    {
    }
}
