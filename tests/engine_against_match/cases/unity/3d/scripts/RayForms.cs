using PurrNet.Cheetah;
using UnityEngine;

// The other forms of a ray
public class RayForms : SimulatedIdentity
{
    public float ray;
    public bool line, lineShort, down;

    [Simulate]
    void FixedUpdate()
    {
        Ray it = new Ray(transform.position, transform.right);
        ray = Physics.Raycast(it, out RaycastHit hit, 100f) ? hit.distance : -1;
        line = Physics.Linecast(transform.position, new Vector3(3, 0, 0));
        lineShort = Physics.Linecast(transform.position, new Vector3(-2, 0, 0));
        down = Physics.Raycast(transform.position, Vector3.down);
    }
}
