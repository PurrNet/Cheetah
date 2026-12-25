// What a ray met, as Unity names it. Down onto scenery: `hit.transform.position` is the place of the object it met,
// (30, -1, 0), though the build gave scenery no Transform, and `hit.transform.GetComponent<PurrRigidbody>()` is none. Down onto the box at (40, 0, 0):
// `hit.transform.GetComponent<PurrRigidbody>()` is its body, of 5 kilograms, and so is `GetComponent<PurrRigidbody>()` of the collider it met, through
// which the box is given an angular damping of a half, once. Down onto the box at (50, 0, 0), which is a part of the
// body there: the collider's attachedRigidbody is that body, of 6 kilograms, and GetComponent<PurrRigidbody>() of the
// collider is none, as an object under a Rigidbody's has none of its own.

using PurrNet.Cheetah;
using UnityEngine;

public class Prober : SimulatedIdentity
{
    public bool onScenery, sceneryHasBody, damped, partHasBody;
    public Vector3 floor;
    public float boxMass, partBodyMass;

    [Simulate]
    void Probe()
    {
        onScenery = Physics.Raycast(new Vector3(30, 3, 0), Vector3.down, out RaycastHit hit, 10f);
        if (onScenery)
        {
            floor = hit.transform.position;
            sceneryHasBody = hit.transform.GetComponent<PurrRigidbody>() != null;
        }
        if (Physics.Raycast(new Vector3(40, 3, 0), Vector3.down, out RaycastHit box, 10f) && box.transform.GetComponent<PurrRigidbody>() != null)
        {
            boxMass = box.transform.GetComponent<PurrRigidbody>().mass; // expect: PCS0902
            if (!damped)
            {
                var body = box.collider.GetComponent<PurrRigidbody>();
                body.angularDamping = 0.5f; // expect: PCS0938
                damped = true;
            }
        }
        // A collider on an object under the body's: its attachedRigidbody is the body above it, and its own object
        // has no Rigidbody
        if (Physics.Raycast(new Vector3(50, 3, 0), Vector3.down, out RaycastHit part, 10f))
        {
            partBodyMass = part.collider.GetComponentInParent<PurrRigidbody>().mass; // expect: PCS0902 PCS0938
            partHasBody = part.collider.GetComponent<PurrRigidbody>() != null;
        }
    }
}
