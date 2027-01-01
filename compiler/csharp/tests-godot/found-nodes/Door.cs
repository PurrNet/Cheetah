using Godot;
using PurrNet.Cheetah;

public partial class Door : SimulatedIdentity
{
    public bool Open;

    public void Toggle()
    {
        Open = !Open;
    }

    [Simulate]
    void Swing()
    {
        if (Open)
            Position += Vector3.Up;
    }
}
