using PurrNet.Cheetah;
using UnityEngine;

// A GameObject or a Transform the simulation's code keeps is the entity it is of (tests/identity-objects). What
// Unity's GameObject has beside its entity, its Transform and its components, the simulation has none of. One the
// code asks nothing else of is Unity's object (Panels.cs).
public class Objects : SimulatedIdentity
{
    public GameObject spawnPoint;
    public UnityEngine.Transform muzzle;
    public Animator animator;
    public int seen;

    // The simulation tests this one as an entity, so it is one in every line below
    [Simulate]
    void There() { if (spawnPoint != null) seen += 1; }

    // Turned off and asked as an entity is, on every machine (tests/identity-active)
    [Simulate]
    void Off() => spawnPoint.SetActive(false);

    [Simulate]
    void On()
    {
        if (spawnPoint.activeSelf) seen += 1;
        if (spawnPoint.activeInHierarchy) seen += 1;
    }

    [Simulate]
    void Named()
    {
        if (spawnPoint.name == "Spawn") seen += 1; // expect: PCS0510
        seen += spawnPoint.layer; // An object's layer is the simulation's (Unity.Physics.Layers)
    }

    // A line that reaches Unity is plain C#, and has no Unity object in a field the simulation keeps as an entity
    [Simulate]
    void Shows() => View(() => animator.SetBool("there", spawnPoint.activeSelf)); // expect: PCS0544

    // A Transform is no thing to destroy, in Unity either
    [Simulate]
    void Ends() => Destroy(muzzle); // expect: PCS0512
}
