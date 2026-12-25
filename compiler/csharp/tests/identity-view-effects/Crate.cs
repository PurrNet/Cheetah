// An effect's prefab made in a View's lambda: `effect`, a
// GameObject of particles that no simulated class is in, is instantiated on each machine once the tick has run, and is
// no prefab of the simulation's, so the match makes no entity of it; `model`, named in the same lambda, stays a field
// that only shows. What the View made, Unity destroys after a time: Unity's own too.

using PurrNet.Cheetah;
using UnityEngine;

public struct Struck : IEvent { public int damage; }

public partial class Crate : SimulatedIdentity
{
    public GameObject effect;   // A prefab of particles and a sound
    public Transform model;     // A child with the mesh, and no simulated script: it only shows
    public int hp = 3;

    [On<Struck>]
    void OnStruck(Struck struck)
    {
        hp -= struck.damage;
        View(() => Instantiate(effect, transform.position, Quaternion.identity));
        View(() =>
        {
            Destroy(Instantiate(effect, model.position, Quaternion.identity), 2f);
            model.localScale = Vector3.one * hp;
        });
    }
}
