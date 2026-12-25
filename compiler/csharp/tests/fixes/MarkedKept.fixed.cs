using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages, unmarked, changing what the simulation owns: `Update` is beside a `LateUpdate`, where a name of its
// own would run otherwise, and is marked under Unity's name; `Awake` and `OnEnable` are written in their own forms
public class MarkedKept : SimulatedIdentity
{
    public int hp;
    public bool lit;
    public float age;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() { hp = 100; }

    [On<Events.Enabled>]
    void OnEnabled() { lit = true; }

    [Simulate]
    void Update() { age += Match.deltaTime; }

    [Simulate]
    void LateUpdate() { age += 1; }
}

