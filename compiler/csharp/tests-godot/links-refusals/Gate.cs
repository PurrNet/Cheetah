using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

// What the match doesn't have of a link, each with what to write
public partial class Gate : SimulatedCharacterBody3D
{
    [Export] public NavigationLink3D Way;
    [Export] public Gate Other;
    public string Which = "Way";

    [Simulate]
    void Run()
    {
        Way.SetNavigationMap(Way.GetNavigationMap()); // expect: PGC0097
        Way.GetRid(); // expect: PGC0097
        Way.Enabled |= true; // expect: PGC0097
        Way.NavigationLayers += 1; // expect: PGC0097
        Way.TravelCost = Way.EnterCost = 1f; // expect: PGC0097
        GetNode<NavigationLink3D>(Which).Enabled = true; // expect: PGC0097
        Other.GetNode<NavigationLink3D>("Way").Enabled = true; // expect: PGC0097
        var made = new NavigationLink3D(); // expect: PGC0097
    }

    [On<Events.LinkReached>]
    void Leap(Events.LinkReached e)
    {
        e.Owner.Position = Position;
        var kept = new Events.LinkReached(); // expect: PCS0533
        if (e.Owner == GetNode<Gate>("Other")) return; // expect: PGC0097
        if (GetNode<NavigationRegion3D>("Bank") != e.Owner) return; // expect: PGC0097
        if (e.Owner == GetNode<NavigationLink3D>(Which)) return; // expect: PGC0097
    }

    public override void _Process(double delta)
    {
        Way.Enabled = false; // expect: PCS0506
        Visible = Way.Enabled;
    }

    [View]
    void Show() => Navigation.SetLinks(this, new List<Navigation.Link>()); // expect: PCS0553
}
