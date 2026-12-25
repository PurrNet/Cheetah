// An effect prefab made where the simulation's code passes, as the scripts people write have it
// (Racing/ExplosiveBarrel.cs): a field set in the Inspector to a prefab of particles and a sound, no simulated class in
// it, instantiated where the barrel goes off, sized and destroyed after a time. It is this machine's, so it is written
// in `View(() => ...)` (PCS0548 says so of it in simulated code): each machine plays it once the tick has run, handed
// the barrel's place and its count of blasts, and the simulation makes no entity of it, nor a prefab of the field.
// The test that the field is set is Unity's, so the `if` is in the View too. compiler/tests/e2e/identity_effects_test.c
// hears them tick by tick.

using PurrNet.Cheetah;
using UnityEngine;

public partial class Barrel : SimulatedIdentity
{
    public GameObject explosionPrefab;
    public int fuse = 3;
    public int blasts;

    [Simulate]
    void Burn()
    {
        transform.position += Vector3.right;
        fuse -= 1;
        if (fuse == 0)
            Explode();
    }

    void Explode()
    {
        blasts += 1;
        View(() =>
        {
            if (explosionPrefab != null)
            {
                GameObject fx = Instantiate(explosionPrefab, transform.position, Quaternion.identity);
                fx.transform.localScale = Vector3.one * blasts;
                Destroy(fx, 3f);
            }
        });
        Destroy(gameObject);
    }
}
