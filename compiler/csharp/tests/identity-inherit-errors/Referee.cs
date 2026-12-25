using PurrNet.Cheetah;

// Reads the static a Singleton<GameManager> keeps: C#'s, not the match's, and what to declare instead
public class Referee : SimulatedIdentity
{
    public int seen;

    [Simulate]
    void Look()
    {
        seen = GameManager.Instance.round; // expect: PCS0530
    }
}
