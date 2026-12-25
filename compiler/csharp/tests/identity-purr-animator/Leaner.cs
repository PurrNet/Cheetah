// The animator handed as a parameter, and asked for where it's used: one binding of the entity's Animated each.

using PurrNet.Cheetah;
using UnityEngine;

public class Leaner : SimulatedIdentity
{
    public float lean;
    public string layer;

    [Simulate] void Lean(PurrAnimator animator) => animator.SetLayerWeight(2, lean);

    [Simulate]
    void Named()
    {
        var animator = GetComponent<PurrAnimator>();
        layer = animator.GetLayerName(1);
        lean = animator.GetLayerWeight(animator.GetLayerIndex(layer));
        animator.SetFloat(layer, lean); // A name worked out while the game runs: looked up by itself
    }
}
