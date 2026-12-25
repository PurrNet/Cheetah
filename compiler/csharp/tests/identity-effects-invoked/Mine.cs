// An effect prefab made by a method that `Invoke` runs later, as the corpus's Racing/ExplosiveBarrel.cs makes its
// explosion (`Invoke("Explode", fuse)`): the method is the simulation's code as its caller's is, so the effect is
// written in `View(() => ...)` as it is in a method called by name (identity-effects' Barrel), which each machine
// plays once, handed the mine's place and its count of blasts, and no entity.
// compiler/tests/e2e/identity_effects_invoked_test.c hears it.

using PurrNet.Cheetah;
using UnityEngine;

public partial class Mine : SimulatedIdentity
{
    public GameObject blastPrefab;
    public int ticks;
    public int blasts;

    [Simulate]
    void Arm()
    {
        transform.position += Vector3.right;
        ticks += 1;
        if (ticks == 2)
            Invoke("Blow", 0.1f);
    }

    void Blow()
    {
        blasts += 1;
        View(() =>
        {
            if (blastPrefab != null)
            {
                GameObject fx = Instantiate(blastPrefab, transform.position, Quaternion.identity);
                fx.transform.localScale = Vector3.one * blasts;
                Destroy(fx, 3f);
            }
        });
        Destroy(gameObject);
    }
}
