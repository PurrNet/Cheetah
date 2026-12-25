// A field the code doesn't say the kind of: the Inspector does.
// `shot` is a GameObject, and what Instantiate makes of it is asked nothing but Unity's Destroy
// after a time, which a spawn and an effect both answer, so the line is written both ways: where the field holds a
// prefab of the simulation's (objects.tprefab's Round, a Bullet) the Gun spawns it, and destroys it after the time;
// where it holds the bake's mark (a prefab of particles, an effect) the line is shown once on each machine and nothing
// is made; where the Inspector left it empty, the simulation's test of it is true, on both, as Unity's is.

using PurrNet.Cheetah;
using UnityEngine;

public partial class Gun : SimulatedIdentity
{
    public GameObject shot;
    public int ticks, fired;

    [Simulate]
    void Fire()
    {
        ticks += 1;
        if (ticks % 2 != 0)
            return;
        if (shot == null)
            return;
        fired += 1;
        var made = Instantiate(shot, transform.position, transform.rotation); // expect: PCS0924
        Destroy(made, 0.1f);
    }
}
