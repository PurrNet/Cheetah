// Ground code makes: two floors with two meters between them, for those who step up half a meter.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Yard : SimulatedIdentity
{
    [On<Events.Spawned>]
    void Lays() => Navigation.SetGround(this, Floor(), step: 0.5f);

    static Navigation.NavMesh Floor() => new Navigation.NavMesh
    {
        vertices = new List<Vector3>
        {
            new Vector3(0, 0, -5), new Vector3(0, 0, 5), new Vector3(9, 0, 5), new Vector3(9, 0, -5),
            new Vector3(11, 0, -5), new Vector3(11, 0, 5), new Vector3(20, 0, 5), new Vector3(20, 0, -5),
        },
        indices = new List<int> { 0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7 },
    };
}
