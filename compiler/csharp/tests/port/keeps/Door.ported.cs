using PurrNet;
using PurrNet.Cheetah;

// Simulated already, with a command written before commands took their sender.
public class Door : SimulatedIdentity
{
    public bool open;

    [Command]
    public void Toggle([Sender] PlayerID sender = default)
    {
        open = !open;
    }
}
