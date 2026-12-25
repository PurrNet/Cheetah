// A View handed what it reads of the simulation as it is at the line: a local, and a field the simulation writes. And
// a View as a method's whole body.
using UnityEngine;
using UnityEngine.UI;
using PurrNet.Cheetah;

public partial class Medic : SimulatedIdentity
{
    public int healed;
    public Slider bar;
    public ParticleSystem glow;

    [On<Events.Spawned>] void OnSpawned(Events.Spawned e) => View(() => glow.Play());

    [On<Damage>] void Mend(Damage d)
    {
        int amount = d.amount * 2;
        healed += amount;
        View(() =>
        {
            if (amount > 4) glow.Play();
            bar.value = healed;
        });
    }
}
