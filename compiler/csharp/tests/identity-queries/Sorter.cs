// Unity's layers, as numbers: a LayerMask field of the ledge's layer
// alone, the Inspector's way to choose layers, handed to a ray; a layer and masks named, which a folder's C# numbers as
// Unity numbers its own and the rest from 8 ("Ledge" is 8); this object's layer and the layer of what a ray meets; and
// the Layer Collision Matrix, Unity's default where the C# is a folder's, every layer meeting every other.

using PurrNet.Cheetah;
using UnityEngine;

public class Sorter : SimulatedIdentity
{
    public LayerMask ledges = 1 << 8;
    public int ledgeLayer, ledgeMask, both, none, bits, mine, metLayer = -1;
    public bool meets;
    public float floorHeight;

    [Simulate]
    void Sort()
    {
        ledgeLayer = LayerMask.NameToLayer("Ledge"); // 8
        ledgeMask = LayerMask.GetMask("Ledge"); // 256
        both = LayerMask.GetMask("Default", "Ledge"); // 257
        none = LayerMask.GetMask(); // 0
        bits = ledges.value; // 256
        mine = gameObject.layer; // 0: on Default
        meets = !Physics.GetIgnoreLayerCollision(0, ledgeLayer); // true
        if (Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 5f, ledges))
            metLayer = hit.collider.gameObject.layer; // 8: the ledge's
        LayerMask floorOnly = LayerMask.GetMask("Default");
        if (Physics.Raycast(transform.position, Vector3.down, out RaycastHit floor, 5f, floorOnly))
            floorHeight = floor.distance; // 2.5: through the ledge to the floor's top
    }
}
