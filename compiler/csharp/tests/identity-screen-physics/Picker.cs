// A player's picker: where its owner's pointer is, in the world. The ray is the owner's camera's, through the owner's
// pointer, and one field of the input however it is written; the query meets the simulation's bodies.

using PurrNet.Cheetah;
using UnityEngine;

public class Picker : SimulatedIdentity
{
    public Vector3 point;
    public bool hit;
    public float distance;

    [Simulate, With<Owner>]
    void Pick()
    {
        // The line to make work, as Unity's manual writes it
        hit = Physics.Raycast(Camera.main.ScreenPointToRay(Input.mousePosition), out RaycastHit at);
        if (hit)
        {
            point = at.point;
            distance = at.distance;
        }
        // The camera named by a local, the ray by another, a reach given: the same ray, so the same field
        var cam = Camera.main;
        Ray ray = cam.ScreenPointToRay(Input.mousePosition);
        if (Physics.Raycast(ray, out RaycastHit again, 100f))
        {
            var target = again.collider.GetComponent<Target>();
            if (target != null)
                target.picked++;
        }
    }
}
