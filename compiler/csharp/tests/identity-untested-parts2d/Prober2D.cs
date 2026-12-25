// ...and in 2D: a Collider2D's switches, its material and offset, a PlatformEffector2D's members, a joint's, and what a
// cast that wasn't asked whether it met something gave (identity-untested-parts has the rest).

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Another object's 2D parts, not tested", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public class Prober2D : SimulatedIdentity
{
    public Prober2D rival;
    public Collider2D shown;
    public PlatformEffector2D ledge;
    public PhysicsMaterial2D ice;
    public Vector2 at;
    public float arc;
    public int ticks;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Prober2D());

    [Simulate]
    void Parts()
    {
        shown.enabled = false; // expect: PCS0938
        if (ticks == 10)
            rival.GetComponent<BoxCollider2D>().isTrigger = true; // expect: PCS0938
        rival.GetComponent<Collider2D>().sharedMaterial = ice; // expect: PCS0938
        ledge.rotationalOffset = 180; // expect: PCS0938
        rival.GetComponent<PlatformEffector2D>().surfaceArc = 90; // expect: PCS0938
        arc = rival.GetComponent<PurrHingeJoint2D>().jointAngle; // expect: PCS0938
    }

    [Simulate]
    void Casts()
    {
        var hit = Physics2D.Raycast(at, Vector2.down);
        at = hit.transform.position; // expect: PCS0938
        if (hit) at = hit.transform.position;
        if (hit.collider != null) hit.collider.enabled = true;
    }
}
