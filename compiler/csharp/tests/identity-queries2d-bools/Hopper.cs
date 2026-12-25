// A Collider2D a 2D query gives, tested as a bool by Unity's object's own conversion: set to a bool, in an `if`, under
// `!` and `&&`, each the entity the query gives tested;
// and kept as a Collider2D, the entity itself.

using PurrNet.Cheetah;
using UnityEngine;

public class Hopper : SimulatedIdentity
{
    public float radius = 0.6f;
    public LayerMask ground = 1;
    public bool grounded, clear, both;
    public int hops;

    [Simulate] public void OnTick()
    {
        grounded = Physics2D.OverlapCircle(transform.position, radius, ground);
        if (Physics2D.OverlapPoint(transform.position + Vector3.down))
            hops++;
        clear = !Physics2D.OverlapCircle(transform.position + Vector3.up * 3f, radius);
        both = grounded && Physics2D.OverlapBox(transform.position, Vector2.one, 0f);
        Collider2D under = Physics2D.OverlapCircle(transform.position, radius, ground);
        if (under != null)
            hops += 2;
    }
}
