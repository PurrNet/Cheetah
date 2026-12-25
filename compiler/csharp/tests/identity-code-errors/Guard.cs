using PurrNet.Cheetah;

public class Guard : SimulatedIdentity
{
    public int alarms;

    public void Alarm() => alarms += 1;
}
