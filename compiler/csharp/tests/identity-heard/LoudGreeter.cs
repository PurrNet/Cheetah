using PurrNet.Cheetah;

public class LoudGreeter : Greeter
{
    protected override void Greet(Events.PlayerJoined joined)
    {
        base.Greet(joined);
        greeted += 9;
    }
}
