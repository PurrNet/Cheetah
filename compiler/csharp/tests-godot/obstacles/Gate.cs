using Godot;
using PurrNet.Cheetah;

// What _Ready finds by its path is in the field from the start, as Godot's own code has it: no change of the match, and never none
public partial class Gate : SimulatedStaticBody3D
{
    NavigationObstacle3D wall;
    NavigationRegion3D way;
    RayCast3D eye;
    CollisionShape3D panel;
    public bool Shut;

    public override void _Ready()
    {
        wall = GetNode<NavigationObstacle3D>("Wall");
        this.way = GetNode<NavigationRegion3D>("%Way");
        eye = GetNode<RayCast3D>("Eye");
        panel = GetNode<CollisionShape3D>("Panel");
    }

    [Simulate]
    void Step()
    {
        wall.AffectNavigationMesh = Shut;
        way.Enabled = !Shut;
        eye.TargetPosition = Vector3.Up;
        panel.Disabled = !Shut;
        if (eye.IsColliding() || GetNode<NavigationObstacle3D>("Wall").Radius > 1f) Shut = !Shut;
    }

    public override void _Process(double delta) => Visible = wall.AffectNavigationMesh;
}
