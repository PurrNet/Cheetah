using Godot;
using PurrNet.Cheetah;

public struct Controls : IInput
{
    public bool Dash, Typo, Scroll, Pull;

    public void Sample()
    {
        Dash = Input.IsActionPressed("dash");
        Typo = Input.IsActionPressed("dsh"); // expect: PGC0006
        Scroll = Input.IsActionPressed("scroll"); // expect: PGC0006
        Pull = Input.IsActionJustPressed("pull"); // expect: PGC0006
    }
}
