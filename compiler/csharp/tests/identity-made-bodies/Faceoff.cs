// The PurrRigidbody of an object, kept on the line after the one that makes it. The object is there once the tick ends,
// and so is the body the field names: compiler/tests/e2e/identity_made_bodies_run_test.c ticks the Purr this lowers to,
// with objects.tprefab for what Unity's bake writes of the prefabs, and holds what each field names from then on. The
// Puck has a body of 2 kilograms; the Sign has none, and the field that keeps the Sign's is null.

using PurrNet.Cheetah;
using UnityEngine;

public class Faceoff : SimulatedIdentity
{
    public GameObject puckPrefab;
    public Disc discPrefab;
    public GameObject signPrefab;

    public PurrRigidbody puck, direct, through, named, sign, frozen, thrown, blank;
    public Disc disc;
    public int ticks;
    public bool puckThere, directThere, throughThere, namedThere, signThere;
    public float mass;
    public bool heavy;

    [Simulate]
    void Run()
    {
        ticks++;
        if (ticks == 1)
        {
            // By the local the object is made in
            var spawned = Instantiate(puckPrefab, new Vector3(0, 0, 0), Quaternion.identity);
            puck = spawned.GetComponent<PurrRigidbody>();
            // On the line that makes it
            direct = Instantiate(puckPrefab, new Vector3(10, 0, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
            // By a field the object was kept in
            disc = Instantiate(discPrefab, new Vector3(20, 0, 0), Quaternion.identity);
            through = disc.GetComponent<PurrRigidbody>();
            // By a local of its own
            var other = Instantiate(discPrefab, new Vector3(30, 0, 0), Quaternion.identity);
            other.number = 4;
            var body = other.GetComponent<PurrRigidbody>();
            named = body;
            // An object with no body has none to keep
            var board = Instantiate(signPrefab);
            sign = board.GetComponent<PurrRigidbody>();
        }
        // What the lines right after set of its body is what it is made with, over the prefab's: a field that keeps the
        // body, a local of its own or the call names it, among the lines that set the object's own fields
        if (ticks == 2)
        {
            var made = Instantiate(discPrefab, new Vector3(40, 0, 0), Quaternion.identity);
            frozen = made.GetComponent<PurrRigidbody>();
            frozen.isKinematic = true;
            made.number = 5;
            frozen.linearVelocity = Vector3.up;
            frozen.useGravity = true;
            thrown = Instantiate(puckPrefab, new Vector3(50, 0, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
            thrown.linearVelocity = Vector3.right * ticks;
            thrown.mass = heavy ? 6 : 3;
            var last = Instantiate(discPrefab, new Vector3(60, 0, 0), Quaternion.identity);
            last.number = 7;
            var body = last.GetComponent<PurrRigidbody>();
            body.linearDamping = 0.5f;
            body.isKinematic = heavy;
            Instantiate(discPrefab, new Vector3(70, 0, 0), Quaternion.identity).GetComponent<PurrRigidbody>().mass = 9;
            // An object with no body gets none
            blank = Instantiate(signPrefab).GetComponent<PurrRigidbody>();
            blank.isKinematic = true;
        }
        puckThere = puck != null;
        directThere = direct != null;
        throughThere = through != null;
        namedThere = named != null;
        signThere = sign != null;
        if (ticks == 3)
        {
            mass = puck.mass; // expect: PCS0902 PCS0938
            puck.isKinematic = true;
            direct.linearVelocity = Vector3.right; // expect: PCS0938
        }
    }
}
