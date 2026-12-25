using PurrNet.Cheetah;
using UnityEngine;

// The simulation's own work after a View: an entity made, an event sent, a helper called. None of it is changed by
// the View before it.
public partial class Turret : SimulatedIdentity
{
    public int shots;
    public int heat;
    public ParticleSystem muzzle;
    public Light glow;

    [Simulate]
    void Fire()
    {
        shots += 1;
        View(() => muzzle.Play());
        if (shots % 4 == 0)
            Spawn(new Bullet { speed = shots });
        Warm();
        if (shots % 3 == 0)
            Spawn(new Bullet { speed = -shots });
        if (shots % 5 == 0)
            entity.Send(new Overheated { by = entity });
    }

    // A method whose one line beside its own state is a View
    void Warm()
    {
        heat += 2;
        if (heat > 20)
            View(() => muzzle.Stop());
    }

    // ...and the light, this machine's each frame
    [View] void Glow() => glow.intensity = heat * 0.25f;

    [On<Overheated>]
    void OnOverheated(Overheated overheated)
    {
        heat = 0;
    }
}

public struct Overheated : IEvent { public Entity by; }
