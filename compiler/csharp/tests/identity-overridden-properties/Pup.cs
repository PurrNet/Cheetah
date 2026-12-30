using PurrNet.Cheetah;
using UnityEngine;

public class Pup : Beast
{
    public override int Weight => base.Weight * 3;
    public override float Height => transform.position.y + 1;
    public override int Legs => Count(2);

    int Count(int pairs) => pairs * 2;

    public override int Reach => base.Reach * 3;
    public int reach, plainReach, foundReach;

    // One command for every Pup: `base` names the Beast's, and the other is the entity's own class's
    [Command, WithOwnership]
    void Stretch()
    {
        plainReach = base.Reach;
        reach = Reach;
        foundReach = GetComponent<Pup>().Reach;
    }

    [Simulate]
    void Wake() => Stretch();

    [On<Events.EarlySpawned>]
    void Begin(Events.EarlySpawned spawned) => transform.position = new Vector3(0, 4, 0);
}
