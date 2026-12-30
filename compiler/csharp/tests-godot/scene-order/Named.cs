using Godot;
using PurrNet.Cheetah;

namespace Game;

// The name a scene's path has in the match: two paths never have one name. GDScript's are the same (PurrLowerScene.prefab_of)
public partial class Named : SimulatedIdentity
{
    [Simulate]
    void Paths()
    {
        AddChild(GD.Load<PackedScene>("res://tests/made/post.tscn").Instantiate<Unit>());
        AddChild(GD.Load<PackedScene>("res://tests__made__post.tscn").Instantiate<Unit>());
        AddChild(GD.Load<PackedScene>("res://coin-2.tscn").Instantiate<Unit>());
        AddChild(GD.Load<PackedScene>("res://a_x2d.tscn").Instantiate<Unit>());
        AddChild(GD.Load<PackedScene>("res://player_x.tscn").Instantiate<Unit>());
        AddChild(GD.Load<PackedScene>("res://unit.scn").Instantiate<Unit>());
        AddChild(GD.Load<PackedScene>("res://_é/𝄞.tscn").Instantiate<Unit>()); // (one for each code point)
    }
}
