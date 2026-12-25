using System.Collections;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public class Meeter : SimulatedIdentity
{
    public int age, grounded, near, crates, pushed, later, checkedAt;
    public float under;

    // A property with code that asks the physics is a function handed it:
    // bool Meeter_Grounded(Transform transform, Box3D.Physics physics)
    public bool Grounded => Physics.Raycast(transform.position, Vector3.down, 5f);

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        StartCoroutine(Later());
        Invoke("Check", 0.2f);
    }

    [Simulate]
    void Look()
    {
        age++;
        if (Grounded) grounded++;
        near = Physics.OverlapSphere(transform.position, 4f).Length;
        // A chain from a query is one loop over what it answers: a query changes nothing, so the loop is written
        // before the line as any chain's is
        crates = Physics.OverlapSphere(transform.position, 4f).Count(c => c.GetComponent<Crate>() != null);
    }

    // The owner's keys beside the physics, in the method the simulation runs and in one it calls:
    // system Meeter_Push(Transform transform, mut Meeter meeter, Box3D.Physics physics, Devices devices, with Owner)
    [Simulate, With<Owner>]
    void Push()
    {
        if (Input.GetKey(KeyCode.Space) && Physics.CheckSphere(transform.position, 1f)) pushed++;
        Held();
    }

    void Held()
    {
        if (Input.GetKeyDown(KeyCode.E) && Physics.Raycast(transform.position, Vector3.down, 5f)) pushed += 10;
    }

    // A coroutine asks after its wait, and loops over what a query answered with a wait for each
    IEnumerator Later()
    {
        yield return new WaitForSeconds(0.1f);
        if (Physics.CheckSphere(transform.position, 4f)) later = age;
        foreach (var found in Physics.OverlapSphere(transform.position, 4f))
        {
            var crate = found.GetComponent<Crate>();
            if (crate != null) crate.seen++;
            yield return null;
        }
    }

    // A method asked for with Invoke
    void Check()
    {
        if (Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 5f))
        {
            checkedAt = age;
            under = hit.distance;
        }
    }
}
