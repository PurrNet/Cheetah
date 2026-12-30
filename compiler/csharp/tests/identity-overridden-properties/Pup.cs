using PurrNet.Cheetah;
using UnityEngine;

public class Pup : Beast
{
    public override int Weight => base.Weight * 3;
    public override float Height => transform.position.y + 1;
    public override int Legs => Count(2);

    int Count(int pairs) => pairs * 2;

    [On<Events.EarlySpawned>]
    void Begin(Events.EarlySpawned spawned) => transform.position = new Vector3(0, 4, 0);
}
