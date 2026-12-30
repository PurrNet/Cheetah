using Godot;
using PurrNet.Cheetah;

public partial class Blaze : Burning
{
    public int Heat;

    [Simulate]
    void Warm()
    {
        if (++Heat == 5) this.QueueFree();
    }
}
