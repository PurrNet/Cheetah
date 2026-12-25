// A part of an enemy's prefab that names the prefab's root, the three ways a Unity developer drags it into a field:
// by its class, by its GameObject and by its Transform. Unity saves each as the root's object in the prefab's own
// file (Assets/Enemies/Wolf.prefab, by hand as Unity writes it), and the bake writes each as `this.root`, the root
// of the prefab whose text it is. The lowering types the first field by its class and the others
// as any entity; compiler/cli/tests/unity_csharp_test.cmake compiles the two together, where a `this.root` given to
// a field that says its entity has an Enemy is held to the root having one.
using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform; // The name both namespaces have

public class Jaw : SimulatedIdentity
{
    public Enemy owner;      // The root, by its class
    public GameObject body;  // ...by its GameObject
    public Transform mount;  // ...and by its Transform
    public Jaw self;         // Its own object, which is `this`
    public int bites;

    [Simulate]
    void Bite()
    {
        if (owner == null || owner.hp <= 0) return;
        if (body == owner.gameObject && mount == owner.transform && self == this) bites += 1;
    }
}
