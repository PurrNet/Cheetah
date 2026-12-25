using PurrNet;
using PurrNet.Cheetah;

// The match's pause: the same tick on every machine. (The docs' example, with PauseMenu)
public class MatchPause : SimulatedIdentity
{
    public bool paused;

    [Command]
    public void SetPaused(bool pause, [Sender] PlayerID sender = default)
    {
        paused = pause;
        Match.timeScale = pause ? 0f : 1f;
    }
}
