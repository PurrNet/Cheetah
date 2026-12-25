using PurrNet.Cheetah;
using UnityEngine;

// A file with both usings at its top says the names the API shares with UnityEngine bare, with no alias, and means
// Unity's: Purr's are
// PurrNet.Cheetah.Builtins'. In a simulated class each lowers as Unity's always has.
public class Launcher : SimulatedIdentity
{
    public Transform muzzle;         // Unity's Transform: an entity of the scene the bake finds
    [Min(0)] public float speed = 4; // Unity's MinAttribute: the Inspector's, nothing of the simulation's
    public Vector3 aim;
    public int fired;

    [Simulate]
    void Fire()
    {
        aim = muzzle.position + Vector3.forward * speed * Match.deltaTime; // the class's own Time: the tick's length // expect: PCS0938
        if (Random.Range(0, 4) == 0) // Unity's Random: Purr's rolls
        {
            fired += 1;
            Debug.Log($"fired {fired}"); // Unity's Debug: Purr's log
        }
    }
}
