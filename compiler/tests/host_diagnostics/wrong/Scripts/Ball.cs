[Simulated]
public partial class Ball : Node3D
{
    int x;
    void SimulateTick()
    {
        x = 1;
        x = Kicked(x);
        Fly(this);
    }
}
