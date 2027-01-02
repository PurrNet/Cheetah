// Ground code makes: two rooms and the doorway between them, for those of its own size.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Yard : SimulatedIdentity
{
    public float widest = 0.3f;
    public bool wider;

    [On<Events.Spawned>]
    void Lays() => Navigation.SetGround(this, Floor());

    [Simulate]
    void Widens()
    {
        if (!wider)
            return;
        wider = false;
        Navigation.SetGround(this, Floor(), radius: widest);
        Navigation.SetGround(entity, Floor(), 0.4f, 0.35f);
    }

    // Nine meters a room, and two for the doorway
    static Navigation.NavMesh Floor() => new Navigation.NavMesh
    {
        vertices = new List<Vector3>
        {
            new Vector3(0, 0, -5), new Vector3(0, 0, 5), new Vector3(9, 0, 5), new Vector3(9, 0, 1), new Vector3(9, 0, -1), new Vector3(9, 0, -5),
            new Vector3(11, 0, -5), new Vector3(11, 0, -1), new Vector3(11, 0, 1), new Vector3(11, 0, 5), new Vector3(20, 0, 5), new Vector3(20, 0, -5),
        },
        indices = new List<int> { 0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5, 4, 3, 8, 4, 8, 7, 11, 6, 7, 11, 7, 8, 11, 8, 9, 11, 9, 10 },
    };
}
