using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Of a class that extends one, whose code is each kind's
public partial class Drawer : Shelved
{
    [Simulate]
    void Slide() => Position += Vector3.Right * DeltaTime;
}
