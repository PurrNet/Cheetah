// Unity's methods called with their arguments named, in another order than the methods have them. C# works arguments
// out in the order they are written, so where that shows (`Next` counts its calls) they are worked out first.

using PurrNet.Cheetah;
using UnityEngine;

public class Shooter : SimulatedIdentity
{
    public Shot shotPrefab;
    public int calls;
    public float reach;
    public Vector3 at;
    public Quaternion turned;
    public bool seen;
    PurrRigidbody rb;

    void Awake() => rb = GetComponent<PurrRigidbody>();

    float Next() => ++calls;

    [Simulate]
    void Moves()
    {
        at = new Vector3(z: Next(), x: Next(), y: 0);
        reach = Mathf.Lerp(t: Next() / 100, a: reach, b: Next());
        at += Vector3.Lerp(t: 0.5f, b: transform.position, a: at) * Mathf.Clamp(max: Next(), min: Next(), value: Next());
        turned = Quaternion.AngleAxis(axis: Vector3.up, angle: Next());
    }

    [Simulate]
    void Pushes()
    {
        rb.AddForceAtPosition(position: transform.position + Vector3.up * Next(), force: Vector3.forward * Next());
        rb.AddForce(mode: ForceMode.Impulse, force: Vector3.up * Next());
        rb.AddExplosionForce(explosionForce: Next(), explosionPosition: Vector3.zero, explosionRadius: 5);
        transform.SetPositionAndRotation(rotation: Quaternion.Euler(z: Next(), y: Next(), x: Next()), position: at);
    }

    [Simulate]
    void Looks()
    {
        seen = Physics.Raycast(maxDistance: Next() * 2, direction: Vector3.down * Next(), origin: transform.position, hitInfo: out RaycastHit hit) && hit.distance < Mathf.Max(b: Next(), a: Next());
        while (reach > Mathf.Min(b: Next(), a: Next()) && calls < 500) reach -= 1;
        if (!seen && Physics.CheckSphere(radius: Next(), position: transform.position + Vector3.up * Next())) seen = true;
    }

    [Simulate]
    void Shoots()
    {
        var shot = Instantiate(rotation: Quaternion.Euler(z: Next(), y: 0, x: Next()), position: at * Next(), original: shotPrefab);
        shot.power = 2;
        reach = Mathf.MoveTowards(maxDelta: Next(), current: Next(), target: 5);
    }
}
