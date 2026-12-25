using PurrNet.Cheetah;

// Only the registered pilot includes this partial. The game's own finish
// rule ends the race well before the registered one-hour ceiling.
public partial class Round
{
    int pilotTicks;

    [Simulate]
    void FinishPilot()
    {
        pilotTicks++;
        if (pilotTicks == 1800) Match.Finish();
    }
}
