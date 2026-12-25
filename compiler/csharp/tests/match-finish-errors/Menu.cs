using PurrNet.Cheetah;
using Clock = PurrNet.Cheetah.Match;
using static PurrNet.Cheetah.Match;

public class Menu : SimulatedIdentity
{
    [View] void Show() => Match.Finish(); // expect: PCS0553
    [View, Native] static void Draw() => Clock.Finish(); // expect: PCS0553
    [On<Events.Spawned>, Local] void Here() => Finish(); // expect: PCS0553
    [View, Native] static void ViaHelper() => Stop();
    static void Stop() => Match.Finish(); // expect: PCS0553

    [Simulate]
    void Play()
    {
        View(() => Match.Finish()); // expect: PCS0543
    }
}
