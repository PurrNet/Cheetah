using PurrNet.Cheetah;

public partial class C08Sensor : SimulatedArea3D
{
    public int Entered;
    public int Exited;

    [On<Events.Touched>]
    void OnEnter(Events.Touched t)
    {
        Entered += 1;
    }

    [On<Events.Parted>]
    void OnExit(Events.Parted p)
    {
        Exited += 1;
    }
}
