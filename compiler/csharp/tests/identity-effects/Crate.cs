// A field of the class above (`debris`, Breakable's) is the class's own as much: a Crate makes its effect from it,
// and keeps a component of Unity's that it has in a local, played under a test of whether there is one: the test is
// Unity's (a shown line), not the guard of a spawn (Identity.Prefabs, Guards).

using PurrNet.Cheetah;
using UnityEngine;

public partial class Crate : Breakable
{
    [Simulate]
    void Rot()
    {
        hp -= 1;
        if (hp > 0)
            return;
        View(() =>
        {
            var dust = Instantiate(debris, transform.position, transform.rotation);
            var particles = dust.GetComponent<ParticleSystem>();
            if (particles != null)
                particles.Play();
        });
        Destroy(gameObject);
    }
}
