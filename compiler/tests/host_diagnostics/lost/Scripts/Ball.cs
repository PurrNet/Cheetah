[Simulated]
public partial class Ball : Node3D
{
    int x, y;
    void SimulateTick()
    {
        x = 1;
        y = x;
        if (x > 2) { y = 3; }
        y = Next() + Next();
    }
}
