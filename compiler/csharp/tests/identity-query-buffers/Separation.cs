// The corpus's separation (RTS/Separation.cs) in simulated code, as it is written but for what makes it simulated: an
// overlap into an array the class keeps for it, `static readonly Collider[] buffer = new Collider[32]`, read to the
// count the call returns, below it. The array is the method's own list, made empty where it starts and filled by the
// call with what the overlap found, the first 32 of it.

using PurrNet.Cheetah;
using UnityEngine;

// Keeps units from stacking on top of each other. One of these on every unit.
public class Separation : SimulatedIdentity
{
    public float radius = 1.2f;
    public float strength = 4f;
    public float maxPush = 3f;
    public LayerMask unitLayer;

    private static readonly Collider[] buffer = new Collider[32];

    [Simulate] public void OnTick()
    {
        int count = Physics.OverlapSphereNonAlloc(transform.position, radius, buffer, unitLayer);
        Vector3 push = Vector3.zero;

        for (int i = 0; i < count; i++)
        {
            Collider c = buffer[i];
            if (c.gameObject == gameObject) continue;

            Vector3 away = transform.position - c.transform.position; // expect: PCS0902
            away.y = 0f;
            float dist = away.magnitude;
            if (dist < 0.0001f)
            {
                // exactly on top of each other, pick any direction
                away = new Vector3(Random.value - 0.5f, 0f, Random.value - 0.5f);
                dist = away.magnitude;
            }

            float weight = 1f - Mathf.Clamp01(dist / radius);
            push += away / dist * weight;
        }

        if (push != Vector3.zero)
        {
            push = Vector3.ClampMagnitude(push * strength, maxPush);
            transform.position += push * Match.deltaTime; // expect: PCS0900
        }
    }
}
