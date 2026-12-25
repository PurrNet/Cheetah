// The other forms a line the Inspector decides takes, and what keeps one a spawn alone. Lowered, not run.

using PurrNet.Cheetah;
using UnityEngine;

public partial class Launcher : SimulatedIdentity
{
    public GameObject flare;    // Dropped, under the object, and Destroyed where it is made: each written both ways
    public Transform smoke;     // A Transform's too, which is otherwise a spawner's
    public GameObject crate;    // Made under another object's Transform: a spawn alone, as the shown line has no
    public Transform hold;      // object of the entity `hold` is
    public GameObject kept;     // What is made is kept in a field: a spawn alone
    public GameObject last;
    public GameObject named;    // Named on a line of the simulation's otherwise than to test that it is set
    public GameObject other;
    public int count;

    [Simulate]
    void Launch()
    {
        count += 1;
        Instantiate(flare); // expect: PCS0924
        if (flare != null)
            Instantiate(flare, transform); // expect: PCS0924
        Destroy(Instantiate(flare, transform.position, Quaternion.identity), 1f); // expect: PCS0924
        Instantiate(smoke, transform.position + Vector3.up * count, Quaternion.identity); // expect: PCS0924
        Instantiate(crate, hold);
        last = Instantiate(kept);
        Instantiate(named);
        other = named;
    }
}
