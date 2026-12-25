using PurrNet.Cheetah;

public partial class C09FreeFaller : SimulatedRigidBody2D
{
    public int Steps;
    public float YAt60;

    [Simulate]
    void Step()
    {
        Steps += 1;
        if (Steps == 60)
            YAt60 = Position.Y;
    }
}
