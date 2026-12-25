// The forms an effect takes, each in `View(...)`. A field typed as one of Unity's own components is an effect too
// (what Instantiate copies is its object), and what it makes may be asked Unity's alone on the lines after
// (`flash.Play()`, Unity's Destroy of its object after a time), or where it is made (`Instantiate(shotSound,
// transform).Play()`, under the entity's own object). A View in the simulation's loop is played each time the loop
// passes it, handed `i` as it is then. One made from a script of the game's own that is no simulated class is asked its
// own methods (`Burst`), plain C#. The spawn beside them is the simulation's: a component made where it's written.

using PurrNet.Cheetah;
using UnityEngine;

public partial class Turret : SimulatedIdentity
{
    public ParticleSystem muzzleFlash;
    public AudioSource shotSound;
    public ParticleSystem impactEffect; // (a GameObject's would be the Inspector's to decide: identity-either)
    public Spark sparkPrefab;
    public int shots;

    [Simulate]
    void Fire()
    {
        shots += 1;
        if (shots % 4 != 0)
            return;
        Spawn(new Bullet { speed = 3 });
        View(() =>
        {
            var flash = Instantiate(muzzleFlash, transform.position, transform.rotation);
            flash.Play();
            Destroy(flash.gameObject, 0.5f);
            Instantiate(shotSound, transform).Play();
        });
        for (int i = 1; i <= 3; i++)
            View(() => Instantiate(impactEffect, transform.position + Vector3.up * i, Quaternion.identity));
        View(() => Instantiate(sparkPrefab, transform.position, Quaternion.identity).Burst(shots));
    }
}
