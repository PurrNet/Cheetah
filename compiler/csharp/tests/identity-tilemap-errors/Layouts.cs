// GridLayout is what declares a Grid's and a Tilemap's members, and either may be behind it

using PurrNet.Cheetah;
using UnityEngine;

public class Layouts : SimulatedIdentity
{
    public GridLayout layout;
    public Vector3Int cell;

    [Simulate]
    void Tick() => cell = layout.WorldToCell(transform.position); // expect: PCS0542
}
