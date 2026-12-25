// The script on one object and the CharacterController on another: a field the Inspector fills, one found in the
// children or on another object's script, one kept in a local, a list, a parameter and a search. Each is read, set and
// moved as the object's own is.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Commander : SimulatedIdentity
{
    public PurrCharacterController walker;      // The Inspector's
    public Walker second;
    public CharacterController unitys;          // Unity's own type names the match's too
    public Vector3 at, center;
    public float height, radius, slope, tall, wasTall;
    public bool grounded, on, moved, rewinds, missing;
    public int touched, found, counted;
    readonly List<PurrCharacterController> all = new List<PurrCharacterController>();

    // Moved at the call: what is read after is where it got to
    [Simulate]
    void Move()
    {
        if (walker == null) return;
        CollisionFlags flags = walker.Move(Vector3.right * 3 * Match.deltaTime);
        touched = (int)flags;
        at = walker.transform.position;
        grounded = walker.isGrounded; // expect: PCS0902
        if ((walker.collisionFlags & CollisionFlags.Below) == 0) walker.Move(Vector3.down * Match.deltaTime); // expect: PCS0902
        var other = second.GetComponent<CharacterController>();
        if (other != null) moved = other.SimpleMove(Vector3.forward);
    }

    // Its settings, its size and its switches
    [Simulate, After(nameof(Move))]
    void Set()
    {
        if (walker == null) return;
        if (Match.tick == 10)
        {
            walker.slopeLimit = 30;
            walker.stepOffset += 0.1f;
            walker.height = 1; // expect: PCS0902
            walker.radius *= 0.5f; // expect: PCS0902
            walker.center = Vector3.up * 0.5f; // expect: PCS0902
            walker.rewind = true; // expect: PCS0938
        }
        if (Match.tick == 20) walker.enabled = false;
        if (Match.tick == 22) { walker.enabled = true; walker.detectCollisions = false; }
        slope = walker.slopeLimit; // expect: PCS0902
        height = walker.height; // expect: PCS0902
        radius = walker.radius; // expect: PCS0902
        center = walker.center; // expect: PCS0902
        rewinds = walker.rewind; // expect: PCS0902
        on = walker.enabled; // expect: PCS0902
        wasTall = walker.Previous().height;
    }

    // Found on another object, in a list and in the whole match
    [Simulate, After(nameof(Set))]
    void Find()
    {
        all.Clear();
        foreach (var c in Object.FindObjectsByType<PurrCharacterController>(FindObjectsSortMode.None)) all.Add(c); // expect: PCS0933
        found = all.Count;
        counted = 0;
        foreach (var c in all)
            if (Standing(c)) counted++;
        if (second.TryGetComponent(out PurrCharacterController its)) tall = its.height;
        missing = GetComponentInChildren<PurrCharacterController>() == null;
        if (unitys != null) unitys.Move(Vector3.back * Match.deltaTime);
    }

    static bool Standing(PurrCharacterController c) => c != null && c.isGrounded;
}
