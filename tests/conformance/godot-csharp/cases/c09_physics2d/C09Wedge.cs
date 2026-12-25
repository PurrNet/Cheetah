using PurrNet.Cheetah;

public partial class C09Wedge : SimulatedRigidBody2D
{
    public int SolidTouched;

    [On<Events.Touched2D>]
    void OnTouched(Events.Touched2D t)
    {
        SolidTouched += 1;
    }
}
