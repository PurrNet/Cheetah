using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

[assembly: Settings(title = "GodotCSharpLinks", tickRate = 60)]

public struct Main : IScene { }

// Every setting of a link: of a field's, one found by its path, those of a list and one just put there
public partial class Gate : SimulatedIdentity
{
    [Export] public bool Open = true;
    [Export] public NavigationLink3D Over;
    [Export] public NavigationLink3D[] Ways;
    [Export] public PackedScene LadderScene;

    NavigationLink3D side;

    public override void _Ready() => side = GetNode<NavigationLink3D>("Side");

    [Simulate]
    void Hold()
    {
        GetNode<NavigationLink3D>("Way").Enabled = Open;
        side.Bidirectional = !Open;
        if (Over.Enabled && !Over.Bidirectional) Over.NavigationLayers |= 1u << 4; // expect: PCS0938
        Over.SetNavigationLayerValue(1, !Over.GetNavigationLayerValue(1));
        Over.StartPosition = new Vector3(0, 0, 1);
        Over.EndPosition += Vector3.Forward * Match.DeltaTime;
        Over.EnterCost = 2;
        Over.TravelCost *= 1.5f;
        if (Open) Over.EnterCost++;
        else --Over.EnterCost;
        Over.SetGlobalEndPosition(Over.GetGlobalStartPosition() + Vector3.Up * Over.TravelCost);
        Over.SetGlobalStartPosition(Over.GetGlobalEndPosition());
        Over.Position += Vector3.Up;
        foreach (var way in Ways)
        {
            if (way == null) continue;
            way.Enabled = way.GlobalPosition.DistanceTo(Position) < way.EndPosition.Length();
            way.NavigationLayers = Over.NavigationLayers;
        }
    }

    [On<Events.Touched>]
    void Met(Events.Touched e)
    {
        var made = LadderScene.Instantiate<Ladder>();
        made.Position = Position;
        GetParent().AddChild(made);
        Navigation.SetLinks(made, new List<Navigation.Link> { new Navigation.Link { EndPosition = Vector3.Up } });
    }

    public override void _Process(double delta) => Visible = Over.Enabled && side.EndPosition.Y > 0f;
}
