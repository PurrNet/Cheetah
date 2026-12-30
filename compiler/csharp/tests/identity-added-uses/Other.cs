using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

// Another object's, and one's the code has just made
public class Other : SimulatedIdentity
{
    public Plain target;
    public Plain kid;
    public Plain made, second, bare;
    public int ticks, seen, onMade, stays;
    public float speed;

    [Simulate]
    void Gives()
    {
        if (ticks++ > 0) return;
        if (target == null) return;
        var shield = target.gameObject.AddComponent<Shield>();
        shield.power = 4; // expect: PCS0906
        if (target.TryGetComponent(out Shield found)) seen = found.power;
        if (target.GetComponent<Shield>() != null) seen += 10;

        made = Instantiate(kid);
        var on = made.gameObject.AddComponent<Shield>();
        on.power = 12;
        on.Boost(1);
        onMade = made.GetComponent<Shield>().power;
        made.gameObject.AddComponent<Mover>().speed = 4; // expect: PCS0906
        second = Instantiate(kid);
        second.gameObject.AddComponent<Shield>().power = 6;

        bare = Spawn(new Plain { id = 2 }).GetComponent<Plain>(); // It has no Transform until it is a Mover
        var mover = bare.gameObject.AddComponent<Mover>();
        mover.speed = 3;
        speed = bare.GetComponent<Mover>().speed;

        // A name for none stays one
        var none = bare.GetComponent<Shield>();
        bare.gameObject.AddComponent<Shield>();
        if (none == null) stays = 1;
        if (bare.GetComponent<Shield>() != null) stays += 10;
    }
}
