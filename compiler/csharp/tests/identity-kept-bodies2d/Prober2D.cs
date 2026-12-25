// What a ray met, as Unity 2D names it. Down onto scenery at (30, -1): `hit.transform.GetComponent<PurrRigidbody2D>()` is none. Down onto the box at
// (40, 0): `hit.transform.GetComponent<PurrRigidbody2D>()` is its body, and so is `GetComponent<PurrRigidbody2D>()` of the collider it met, through which
// the box is given an angular damping of a half, once. Down onto the box at (50, 0), which is a part of the body there:
// the collider's attachedRigidbody is that body, and GetComponent<PurrRigidbody2D>() of the collider is none, as an object
// under a Rigidbody2D's has none of its own.

using PurrNet.Cheetah;
using UnityEngine;

public class Prober2D : SimulatedIdentity
{
    public bool onScenery, sceneryHasBody, boxHasBody, damped, partHasBody, partOwnBody;
    public Vector2 partBodyPlace;

    [Simulate]
    void Probe()
    {
        var hit = Physics2D.Raycast(new Vector2(30, 3), Vector2.down, 10f);
        onScenery = hit.collider != null;
        if (onScenery)
            sceneryHasBody = hit.transform.GetComponent<PurrRigidbody2D>() != null;
        var box = Physics2D.Raycast(new Vector2(40, 3), Vector2.down, 10f);
        if (box && box.transform.GetComponent<PurrRigidbody2D>() != null)
        {
            boxHasBody = true;
            if (!damped)
            {
                var body = box.collider.GetComponent<PurrRigidbody2D>();
                body.angularDamping = 0.5f; // expect: PCS0938
                damped = true;
            }
        }
        // A collider on an object under the body's: its attachedRigidbody is the body above it, and its own object
        // has no Rigidbody2D
        var part = Physics2D.Raycast(new Vector2(50, 3), Vector2.down, 10f);
        if (part)
        {
            var above = part.collider.GetComponentInParent<PurrRigidbody2D>();
            partHasBody = above != null;
            if (partHasBody)
                partBodyPlace = above.position; // expect: PCS0902
            partOwnBody = part.collider.GetComponent<PurrRigidbody2D>() != null;
        }
    }
}
