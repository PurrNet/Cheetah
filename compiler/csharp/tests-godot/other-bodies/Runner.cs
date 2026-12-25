using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Runner : Walker
{
    protected override void Steer() { Velocity = new Vector3(1, 0, 0); MoveAndSlide(); }
}
