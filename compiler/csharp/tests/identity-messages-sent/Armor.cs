using PurrNet.Cheetah;
using UnityEngine;

// A Shield's `OnHit`, heard through Shield's
public class Armor : Shield
{
    protected override void OnHit() { points -= 2; }
}
