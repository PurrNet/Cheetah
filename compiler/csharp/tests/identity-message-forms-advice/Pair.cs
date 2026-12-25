using PurrNet.Cheetah;
using UnityEngine;

// `Awake` and `OnEnable`, unmarked, each changing what the simulation owns: each is told its own form, `OnEnable`'s
// of `Enabled`, which runs after `Awake`'s as Unity's does
public class Pair : SimulatedIdentity
{
    public int hp;
    public bool lit;

    void Awake()
    {
        hp = 100; // expect: PCS0506
    }

    void OnEnable()
    {
        lit = true; // expect: PCS0506
    }
}
