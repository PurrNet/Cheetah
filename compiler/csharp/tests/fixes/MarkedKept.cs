using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages, unmarked, changing what the simulation owns: `Update` is beside a `LateUpdate`, where a name of its
// own would run otherwise, and is marked under Unity's name; `Awake` and `OnEnable` are written in their own forms
public class MarkedKept : SimulatedIdentity
{
    public int hp;
    public bool lit;
    public float age;

    void Awake() { hp = 100; }

    void OnEnable() { lit = true; }

    void Update() { age += Time.deltaTime; }

    void LateUpdate() { age += 1; }
}

