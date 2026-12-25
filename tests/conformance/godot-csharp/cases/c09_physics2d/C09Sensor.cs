using PurrNet.Cheetah;

public partial class C09Sensor : SimulatedArea2D
{
    public int Entered;
    public int Exited;

    [On<Events.Touched2D>]
    void OnEnter(Events.Touched2D t)
    {
        Entered += 1;
    }

    [On<Events.Parted2D>]
    void OnExit(Events.Parted2D p)
    {
        Exited += 1;
    }
}
