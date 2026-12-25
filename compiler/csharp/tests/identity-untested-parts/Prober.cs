// Uses of what another object has beside its own class, which the developer didn't test: each is said at its line, by the
// reference as the line writes it and by the component (compiler/src/untested.c). What an
// engine's cast or message met, and what the object itself has, needs no test. says.expected has the words.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Another object's parts, not tested", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public class Prober : SimulatedIdentity
{
    public GameObject other;
    public Prober rival;
    public Collider gate;
    public Collider[] gates;
    public int seen;
    public bool solid;
    public Vector3 at;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Prober());

    [Simulate]
    void Parts()
    {
        other.GetComponent<Health>().Hurt(1); // expect: PCS0938
        other.GetComponent<Health>().hp = 3; // (one change with the line above, and said there)
        other.GetComponent<CharacterController>().Move(Vector3.up * Match.deltaTime); // expect: PCS0938
        other.GetComponent<PurrAnimator>().SetTrigger("Taunted"); // expect: PCS0938
        other.GetComponent<PurrRigidbody>().mass = 2; // expect: PCS0938
        other.GetComponent<BoxCollider>().isTrigger = true; // expect: PCS0938
        seen = other.GetComponentInChildren<Health>().hp; // expect: PCS0902 PCS0938
        seen += other.GetComponentInParent<Health>().hp; // expect: PCS0902 PCS0938
    }

    [Simulate]
    void Colliders()
    {
        gate.enabled = false; // expect: PCS0938
        solid = !gate.isTrigger;
        gates[seen % gates.Length].enabled = false; // expect: PCS0938
        GetComponent<Collider>().enabled = true;
        at = rival.transform.GetChild(0).position; // expect: PCS0938
    }

    [Simulate]
    void Casts()
    {
        if (!Physics.Raycast(at, Vector3.down, out RaycastHit hit)) return;
        at = hit.transform.position;
        hit.collider.enabled = true;
        hit.collider.GetComponent<Health>().Hurt(1); // expect: PCS0938
        hit.transform.GetComponent<PurrRigidbody>().mass = 3; // expect: PCS0938
    }

    [On<Events.Touched>]
    void OnTouched(Events.Touched touched)
    {
        at = touched.other.transform.position;
        touched.other.GetComponent<Health>().Hurt(2); // expect: PCS0938
    }

    // Tested, in each of these
    [Simulate]
    void Tested()
    {
        var health = other.GetComponent<Health>();
        if (health != null) health.Hurt(1);
        if (other.TryGetComponent(out Health there)) there.Hurt(1);
        other.GetComponent<Health>()?.Hurt(1);
        if (Lives(rival)) rival.Mark(); // expect: PCS0906
        if (gate) gate.enabled = true;
        bool met = Physics.Raycast(at, Vector3.down, out RaycastHit hit);
        if (met) hit.collider.enabled = true;
    }

    static bool Lives(Prober of) => of != null && of.seen >= 0;

    void Mark() => seen = 0;
}
