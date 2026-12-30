using PurrNet.Cheetah;

public class Blinker : SimulatedIdentity, ILook
{
    public float time;

    public bool Look()
    {
        time += Match.deltaTime;
        return time > 1f;
    }
}
