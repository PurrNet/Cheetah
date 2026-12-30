using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Asks : SimulatedIdentity
{
    public int hp;
    public ParticleSystem sparks;
    public Asks target;
    public PurrRigidbody pushed;

    [Simulate]
    void Unknown()
    {
        if (GetComponent<IDamageable>() != null) hp += 1; // expect: PCS0504
    }

    [Simulate]
    void Unitys()
    {
        if (GetComponent<ArticulationBody>() != null) hp += 1; // expect: PCS0510
    }

    // Unity's Rigidbody is the entity's body (Lowerer.Unity.Physics.cs): what it doesn't carry is said, with why
    [Simulate]
    void Swept() => hp = GetComponent<PurrRigidbody>().GetAccumulatedForce().y > 0 ? 1 : 0; // expect: PCS0533

    // ...and a blast's arguments by name, which are lowered in their order
    [Simulate]
    void Blown() => GetComponent<PurrRigidbody>().AddExplosionForce(explosionForce: 10, explosionPosition: Vector3.zero, explosionRadius: 5); // expect: PCS0533

    // Another object's body as the tick started, sent to a place: the one it is now is sent
    [Simulate]
    void Moved() => pushed.Previous().MovePosition(Vector3.up); // expect: PCS0528

    [Simulate]
    void Modes()
    {
        var rb = GetComponent<PurrRigidbody>();
        rb.AddForce(Vector3.up, hp > 0 ? ForceMode.Impulse : ForceMode.Force); // expect: PCS0533
    }

    [Simulate]
    void Chained()
    {
        var rb = GetComponent<PurrRigidbody>();
        hp = (rb.useGravity = false) ? 1 : 0; // expect: PCS0533
    }

    [Simulate]
    void Others() => hp = (target.GetComponent<PurrRigidbody>().useGravity = false) ? 1 : 0; // expect: PCS0528

    // ...and as the tick started, which can't be changed at all
    [Simulate]
    void Before() => pushed.Previous().mass = 2; // expect: PCS0528

    [Simulate]
    void PushedBefore() => pushed.Previous().AddForce(Vector3.up); // expect: PCS0528

    [Simulate]
    void Tried()
    {
        if (target.TryGetComponent(out PurrRigidbody body)) hp += 1;
        PurrRigidbody kept;
        if (target.TryGetComponent(out kept)) hp += 1; // expect: PCS0504
    }

    // ...and a method that uses its own, called for another object: that object's body, handed in an Edit
    [Simulate]
    void KicksOther() => target.Kick();

    public void Kick() => GetComponent<PurrRigidbody>().AddForce(Vector3.up, ForceMode.Impulse);

    [Simulate]
    void Devices()
    {
        if (Input.anyKey) hp += 1; // expect: PCS0510
    }

    // Unity's Physics queries ask the simulation's physics (Lowerer.Unity.Physics.Queries.cs): what they don't carry is
    // said, with why and what to write
    [Simulate]
    void Rays()
    {
        if (Physics.Raycast(Vector3.zero, Vector3.up)) hp += 1;
        hp += Physics.OverlapSphereNonAlloc(Vector3.zero, 1, null); // expect: PCS0533
        if (Physics.queriesHitTriggers) hp += 1; // expect: PCS0533
        if (LayerMask.LayerToName(8) == "Ghost") hp += 1; // expect: PCS0533
        if (Physics.CheckSphere(Vector3.zero, 1, -1, hp > 0 ? QueryTriggerInteraction.Ignore : QueryTriggerInteraction.Collide)) hp += 1; // expect: PCS0533
        var how = QueryTriggerInteraction.Ignore; // expect: PCS0533
        if (Physics.Raycast(Vector3.zero, Vector3.up, out RaycastHit met) && met.collider.isTrigger) hp += 1;
        if (Physics.Raycast(Vector3.zero, Vector3.up, out RaycastHit shut)) shut.collider.enabled = false;
        GetComponent<Collider>().enabled &= hp > 0;
        Physics.IgnoreLayerCollision(8, 9); // expect: PCS0533
    }

    [Simulate]
    void Named()
    {
        if (hideFlags == HideFlags.None) hp += 1; // expect: PCS0510
    }

    [Simulate]
    void Objects() => Destroy(sparks); // expect: PCS0510

    [Simulate]
    void Layer() => gameObject.layer += 1; // expect: PCS0533

    // A layer is known by its name when the code is compiled (Lowerer.Unity.Physics.Layers.cs)
    public string ghostLayer = "Ghost";
    public LayerMask mask;

    [Simulate]
    void Layers()
    {
        hp += LayerMask.NameToLayer(ghostLayer); // expect: PCS0538
        hp += LayerMask.GetMask(""); // expect: PCS0538
        hp += LayerMask.GetMask(new[] { "Ghost", "Water" }); // expect: PCS0533
    }

    // One the entity may not have, written where Purr can't tell it is there
    [Simulate]
    void Later()
    {
        hp += 1;
        var shield = GetComponent<Shield>(); // expect: PCS0901
        if (shield != null) hp += 1;
        shield.left -= 1; // expect: PCS0511
    }

    [Simulate]
    void Delayed() => Destroy(GetComponent<Shield>(), 2); // expect: PCS0512

    [Simulate]
    void Now() => DestroyImmediate(gameObject); // expect: PCS0512

    [Simulate]
    void NoTransform() => Destroy(transform); // expect: PCS0512

    // A struct taken out of the entity is a copy
    [Simulate]
    void Given()
    {
        var added = AddComponent<Armor>();
        added.plates = 2; // expect: PCS0520
    }

    [Simulate]
    void Copy()
    {
        var armor = GetComponent<Armor>();
        armor.plates -= 1; // expect: PCS0520
    }

}
