using PurrNet.Cheetah;
using UnityEngine;

// What `Awake` or `Start` gives a field the Inspector shows, as a statement of its own, replaces the Inspector's
// object; their forms, the [On<T>] methods of `EarlySpawned` and `Spawned`, do the same: the camera is `Camera.main`'s
// name and the body the entity's own, as they were under Unity's names. (The camera given is a line shown, which makes
// the class `partial`)
public partial class Aimer : SimulatedIdentity
{
    public Camera eye;
    public PurrRigidbody body;
    public Vector3 at;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        body = GetComponent<PurrRigidbody>();
    }

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        View(() => eye = Camera.main);
    }

    [Simulate, With<Owner>]
    void Aim()
    {
        at = eye.ScreenToWorldPoint(Input.mousePosition);
        body.AddForce(Vector3.up);
    }
}
