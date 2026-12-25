using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Sitter : Walker
{
    public bool Down;
    protected override void Steer() { Down = IsOnFloor(); }
}
