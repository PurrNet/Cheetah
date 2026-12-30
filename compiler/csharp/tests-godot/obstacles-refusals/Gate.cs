using Godot;
using PurrNet.Cheetah;

// What the match doesn't have of an obstacle or a region, each with what to write
public partial class Gate : SimulatedIdentity
{
    [Export] public NavigationObstacle3D Wall;
    [Export] public NavigationRegion3D Way;
    [Export] public Gate Other;
    public bool Met;
    public string Which = "Wall";

    [Simulate]
    void Run()
    {
        Wall.SetNavigationMap(Wall.GetNavigationMap()); // expect: PGC0097
        Wall.GetRid(); // expect: PGC0097
        Wall.AvoidanceEnabled |= Met; // expect: PGC0097
        Wall.AvoidanceLayers += 1; // expect: PGC0097
        Wall.Vertices[0] = Vector3.One; // expect: PGC0097
        Wall.Vertices[0].X = 1f; // expect: PGC0097
        Wall.Radius = Wall.Height = 1f; // expect: PGC0097
        Wall.Radius++; // expect: PGC0097
        Way.NavigationMesh = null; // expect: PCS0548
        Way.TravelCost = 2f; // expect: PGC0097
        Way.BakeNavigationMesh(); // expect: PGC0097
        GetNode<NavigationObstacle3D>(Which).Radius = 1f; // expect: PGC0097
        Other.GetNode<NavigationRegion3D>("Way").Enabled = true; // expect: PGC0097
        var made = new NavigationObstacle3D(); // expect: PGC0097
    }

    public override void _Process(double delta)
    {
        Wall.Radius = 1f; // expect: PCS0506
        Visible = Wall.AffectNavigationMesh;
    }
}
