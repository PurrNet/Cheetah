using PurrNet.Cheetah;
using UnityEngine;

public class Shooter : SimulatedIdentity
{
    public bool hitAny;
    public int seen;

    [Simulate, With<Owner>]
    void FireFromInput()
    {
        if (!Input.GetKeyDown(KeyCode.F)) return;
        if (!PurrPhysics.Rewind(out var world)) return;
        if (world.Raycast(transform.position, transform.forward, out var hit, 50f))
        {
            hitAny = true;
            var target = hit.collider.GetComponent<Target>();
            if (target != null) target.hits += 1;
        }
        seen = world.OverlapSphere(transform.position, 2f).Length;
        hitAny = hitAny || world.CheckBox(transform.position, Vector3.one);
    }

    [Simulate, With<Owner>]
    void FireExplicit(in AimInput input, ViewTime time)
    {
        if (!input.fire) return;
        if (!PurrPhysics.Rewind(time, out var world)) return;
        var all = world.RaycastAll(transform.position, input.aim, 50f, Physics.DefaultRaycastLayers, QueryTriggerInteraction.Ignore);
        seen = all.Length;
        hitAny = world.SphereCast(new Ray(transform.position, input.aim), 0.25f, out _, 20f)
              || world.BoxCast(transform.position, Vector3.one * 0.5f, input.aim, Quaternion.identity, 20f)
              || world.CapsuleCast(transform.position, transform.position + Vector3.up, 0.25f, input.aim, 20f)
              || world.Linecast(transform.position, transform.position + input.aim * 10f);
    }
}
