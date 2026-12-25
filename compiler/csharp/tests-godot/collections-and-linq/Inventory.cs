using System.Collections.Generic;
using System.Linq;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "CollectionsAndMath", tickRate = 60)]

public struct Main : IScene { }

public partial class Inventory : SimulatedIdentity
{
    public List<int> Items = new List<int>();
    public Dictionary<int, int> Counts = new Dictionary<int, int>();
    public HashSet<int> Tags = new HashSet<int>();
    public float Roll;
    public Vector3 Aim = Vector3.Forward;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Inventory());
    }

    [Simulate]
    void Step()
    {
        Roll = GD.Randf() + (float)GD.RandRange(0.0, 1.0);
        if (Items.Count < 4)
        {
            int id = GD.RandRange(0, 10);
            Items.Add(id);
            Tags.Add(id);
            Counts[id] = Items.Count(x => x == id);
            Tags.Add(GD.RandRange(id, Items.Count * 2));
        }
        Aim = Aim.Lerp(Vector3.Right, Mathf.Clamp(Match.DeltaTime, 0f, 1f)).Normalized();
    }
}
