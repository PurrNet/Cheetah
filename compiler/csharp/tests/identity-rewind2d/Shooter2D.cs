using PurrNet.Cheetah;
using UnityEngine;

public class Shooter2D : SimulatedIdentity
{
    public bool hitAny;
    public int seen;

    [Simulate, With<Owner>]
    void FireFromInput()
    {
        if (!Input.GetKeyDown(KeyCode.F)) return;
        if (!PurrPhysics2D.Rewind(out var world)) return;
        var hit = world.Raycast(transform.position, Vector2.right, 50f);
        if (hit)
        {
            hitAny = true;
            var target = hit.collider.GetComponent<Target2D>();
            if (target != null) target.hits += 1;
        }
        seen = world.OverlapPointAll(transform.position).Length;
        if (world.OverlapCircle(transform.position, 2f)) hitAny = true;
    }

    [Simulate, With<Owner>]
    void FireExplicit(in AimInput2D input, ViewTime time)
    {
        if (!input.fire) return;
        if (!PurrPhysics2D.Rewind(time, out var world)) return;
        seen = world.RaycastAll(transform.position, input.aim, 50f).Length;
        if (world.CircleCast(transform.position, 0.25f, input.aim, 20f)) hitAny = true;
        if (world.BoxCast(transform.position, Vector2.one, 0f, input.aim, 20f)) hitAny = true;
        if (world.Linecast(transform.position, (Vector2)transform.position + input.aim * 10f)) hitAny = true;
    }
}
