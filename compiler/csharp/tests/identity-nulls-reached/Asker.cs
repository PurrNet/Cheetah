// `?.`, `??` and `??=` of what names another entity without being its class: a PurrRigidbody, a PurrWheelCollider, a
// Transform and a GameObject. Each asks what `!= null` asks, and reads or changes only where there is one. The crate
// (4 kilograms, at (3, 0, 0), at rest) and the wheel (steered by 10) are there until the sixth tick, when Ends destroys
// them; `lost` names nothing all along, and `place` and `thing` name the crate's object from the first tick, by `?.` and
// `??` themselves. `seen` is given the crate's Transform once and keeps it: it is null once the crate is destroyed, as
// Unity's is. compiler/tests/e2e/identity_nulls_reached_run_test.c ticks it.

using PurrNet.Cheetah;
using UnityEngine;

public class Asker : SimulatedIdentity
{
    public Thing box, rim;
    public PurrRigidbody crate, lost, either, filled;
    public PurrWheelCollider wheel, noWheel;
    public Transform place, nowhere, seen;
    public GameObject thing, made;
    public Asker other;

    public int ticks;
    public float mass, lostMass, steer, noSteer, speed;
    public bool heavy, still, standing, there, chained, unset, isOn, ownBody, ownWheel, wasSeen, isSeen, noneSeen, madeThere;
    public float? kept;
    public Vector3 where, whereNot, at, whose;

    [Simulate, Before(nameof(Reads))]
    void Finds()
    {
        ticks += 1;
        if (ticks != 1)
            return;
        crate = box.GetComponent<PurrRigidbody>();
        wheel = rim.GetComponent<PurrWheelCollider>();
        other = this;
    }

    [Simulate]
    void Reads()
    {
        mass = crate?.mass ?? -1;
        lostMass = lost?.mass ?? -1;
        steer = wheel?.steerAngle ?? -1;
        noSteer = noWheel?.steerAngle ?? -1;
        standing = wheel?.isGrounded ?? true;
        heavy = crate?.mass > 2;
        still = crate?.linearVelocity.x == 0;
        speed = crate?.linearVelocity.magnitude ?? -1;
        kept = crate?.mass;
        at = crate?.transform.position ?? Vector3.down;
    }

    [Simulate]
    void Names()
    {
        either = lost ?? crate;
        filled ??= crate;
        place ??= crate?.transform;
        thing = place?.gameObject ?? gameObject;
        where = place?.position ?? Vector3.down;
        whereNot = nowhere?.position ?? Vector3.down;
        whose = thing?.transform.position ?? Vector3.down;
        isOn = thing?.activeSelf ?? false;
    }

    // A Transform and a GameObject kept, tested: whether the object is there still. One spawned this tick is
    [Simulate]
    void Keeps()
    {
        if (ticks == 2)
            seen = place;
        wasSeen = seen != null;
        isSeen = seen;
        noneSeen = seen is null;
        if (ticks == 2)
        {
            made = Spawn(new Thing()).GetComponent<Thing>().gameObject;
            madeThere = made != null;
        }
    }

    // What a `?.` gives that is a reference itself is there where all of it is
    [Simulate]
    void Chains()
    {
        there = other?.crate != null; // expect: PCS0902
        unset = other?.lost == null && other?.nowhere is null; // expect: PCS0902
        chained = (other?.lost ?? other?.crate) != null; // expect: PCS0902
    }

    // The object's own body, which it may lack, tested where it's asked for: a wheel's the same
    [Simulate]
    void Own()
    {
        ownBody = GetComponent<PurrRigidbody>() != null; // expect: PCS0901
        ownWheel = GetComponent<PurrWheelCollider>(); // expect: PCS0901
        if (GetComponent<PurrRigidbody>()?.isKinematic == true) // expect: PCS0901
            speed = 0;
    }

    // Each a change of the other where there is one, and nothing where there is none
    [Simulate]
    void Changes()
    {
        lost?.AddForce(Vector3.up, ForceMode.Impulse);
        other?.lost?.WakeUp();
        noWheel?.ConfigureVehicleSubsteps(5, 1, 2);
        nowhere?.Translate(Vector3.up); // expect: PCS0903
        if (ticks == 3)
            crate?.AddForce(Vector3.right * 4, ForceMode.Impulse);
        if (ticks == 4)
            other?.wheel?.ResetSprungMasses();
        if (ticks == 5)
            crate?.gameObject.SetActive(false);
    }

    [Simulate, After(nameof(Changes))]
    void Ends()
    {
        if (ticks != 6)
            return;
        Destroy(crate.gameObject); // expect: PCS0938
        Destroy(wheel.gameObject); // expect: PCS0938
    }
}
