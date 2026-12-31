using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

// Links that code gives its own node, changes and takes away
public partial class Ladder : SimulatedIdentity
{
    [Export] public float Tall = 3f;
    public List<Navigation.Link> Rungs = new List<Navigation.Link>();

    [On<Events.Spawned>]
    void Stand()
    {
        var up = new Navigation.Link { StartPosition = Vector3.Back, EndPosition = new Vector3(0, Tall, -1), Bidirectional = false, NavigationLayers = 1 | 1 << 2 };
        up.TravelCost = 3f;
        if (up.Enabled) Navigation.SetLinks(this, new List<Navigation.Link> { up });
    }

    [Command, WithOwnership]
    void AddDrop()
    {
        var down = new Navigation.Link { StartPosition = new Vector3(0, Tall, -1), EnterCost = 2f };
        down.EndPosition.Z = 2f;
        down.Enabled = Tall > down.EndPosition.Z;
        Rungs.Add(down);
        Navigation.SetLinks(this, Rungs);
    }

    [Command, WithOwnership]
    void Fold() => Navigation.SetLinks(this, new List<Navigation.Link>());
}
