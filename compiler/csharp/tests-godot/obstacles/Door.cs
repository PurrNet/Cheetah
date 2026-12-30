using Godot;
using PurrNet.Cheetah;

public struct Main : IScene { }

// A door by a hole its obstacle cuts, and by the region in its way, found by their paths and shown by this machine's own code
public partial class Door : SimulatedIdentity
{
    [Export] public bool Shut = true;

    [Simulate]
    void Hold()
    {
        var wall = GetNode<NavigationObstacle3D>("Wall");
        if (wall.AffectNavigationMesh == Shut) return;
        wall.AffectNavigationMesh = Shut;
        GetNode<NavigationRegion3D>("../Way").Enabled = !Shut;
    }

    [Command, WithOwnership]
    public void Toggle() => Shut = !Shut;

    public override void _Process(double delta) => Visible = GetNode<NavigationObstacle3D>("Wall").AffectNavigationMesh && GetNode<NavigationRegion3D>("../Way").Enabled;
}
