using Godot;
using PurrNet.Cheetah;

public partial class Lever : SimulatedIdentity
{
    [Export] public Door Other;
    public string Which = "../Door";

    [Simulate]
    void Pull()
    {
        GetNode<Door>(Which).Open = true; // expect: PGC0209
        Other.GetNode<Door>("../Door").Open = true; // expect: PGC0209
        GetNode<Door>("/root/Main/Door").Open = true; // expect: PGC0209
        GetTree().CurrentScene.GetNode<Door>(Which).Open = true; // expect: PGC0209
        GetNode<Label>("../Label").Text = "x"; // expect: PCS0548
    }
}
