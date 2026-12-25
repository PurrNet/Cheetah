// A MeshCollider's mesh in the simulation's code (Lowerer.Unity.Physics.Queries.cs, PhysicsMember): the simulation has
// the mesh the editor exported as the game was built, so code that reads or sets it is
// refused, with what to do instead.

using PurrNet.Cheetah;
using UnityEngine;

public class Meshes : SimulatedIdentity
{
    public MeshCollider ground;
    public bool had;

    [Simulate]
    void Swap()
    {
        had = ground.sharedMesh != null; // expect: PCS0533
        ground.sharedMesh = null; // expect: PCS0533
    }
}
