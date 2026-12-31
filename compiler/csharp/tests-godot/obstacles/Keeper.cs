using Godot;
using PurrNet.Cheetah;

// Every setting of an obstacle and of a region, its own node's, another's and those of a list
public partial class Keeper : SimulatedCharacterBody3D
{
    [Export] public Door Door;
    [Export] public NavigationObstacle3D KeepOut;
    [Export] public NavigationObstacle3D[] Walls;
    [Export] public NavigationRegion3D[] Ways;
    [Export] public PackedScene CrateScene;
    [Export] public Vector3[] Corners;
    public int Seen;
    public Navigation.Obstacle Kept;

    [Simulate]
    void Guard(PurrNavigationAgent3D agent)
    {
        agent.TargetPosition = Door.Position; // expect: PCS0938
        agent.TimeHorizonObstacles = 0.5f;
        KeepOut.Velocity = Velocity; // expect: PCS0938
        KeepOut.Velocity *= 0.5f;
        KeepOut.Radius++;
        KeepOut.Radius = Mathf.MoveToward(KeepOut.Radius, 2f, Match.DeltaTime);
        if (KeepOut.GetAvoidanceLayerValue(3)) KeepOut.SetAvoidanceLayerValue(3, false);
        KeepOut.AvoidanceLayers |= 1u << 4;
        if ((KeepOut.AvoidanceLayers & 4) != 0) KeepOut.Height += 0.5f;
        foreach (var wall in Walls)
        {
            if (wall == null) continue;
            wall.AvoidanceEnabled = wall.GlobalPosition.DistanceTo(Position) > wall.Radius;
            wall.CarveNavigationMesh = !wall.Use3DAvoidance;
            if (wall.Vertices.Length > 2) Seen += wall.Vertices.Length;
            else wall.Vertices = Corners;
        }
        if (Ways.Length > 1 && Ways[0] != null && Ways[1] != null && Ways[0].Enabled)
        {
            Ways[1].SetNavigationLayerValue(2, !Ways[0].GetNavigationLayerValue(2));
            Ways[0].NavigationLayers = Ways[1].NavigationLayers;
        }
    }

    [On<Events.WaypointReached>]
    void Drop(Events.WaypointReached at)
    {
        var made = CrateScene.Instantiate<Crate>();
        made.Position = at.Position;
        GetParent().AddChild(made);
        var shape = new Navigation.Obstacle { Radius = 0.5f, Velocity = Vector3.Right };
        shape.Height = 2f;
        if (shape.AvoidanceEnabled) Navigation.SetObstacle(made, shape);
        Kept = shape;
        Kept.AvoidanceLayers = 2;
    }

    [On<Events.Touched>]
    void Met(Events.Touched e)
    {
        if (e.Other is NavigationObstacle3D met) met.Use3DAvoidance = true;
    }
}
