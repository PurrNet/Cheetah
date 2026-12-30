using Godot;
using PurrNet.Cheetah;

// What the code asks of the Input Map has to be named as it's built: an action it has, and an `exactMatch` that is
// `true` or `false`
public struct Controls : IInput
{
    public bool Dash, Typo, Named, Exact;

    public void Sample()
    {
        string name = Dash ? "dash" : "scroll";
        Dash = Input.IsActionPressed("dash");
        Typo = Input.IsActionPressed("dsh"); // expect: PGC0006
        Named = Input.IsActionPressed(name); // expect: PCS0522
        Exact = Input.IsActionPressed("dash", Typo); // expect: PCS0522
    }

    public void Sanitize()
    {
        Dash = Dash && !Input.IsActionPressed("dash"); // expect: PCS0510
    }
}
