// A reference says its class, so purrc knows which entities a line can reach through it. A line that reads, through
// an `Enemy`, a component no entity that is an Enemy ever has can find nothing, whatever the match does: purrc refuses
// it at the C# line (purrc.expected), where a plain entity read a zero in silence. Here nothing is made with both an
// Enemy and a Body (Rules.cs).

using PurrNet.Cheetah;

public class Watcher : SimulatedIdentity
{
    public Enemy target;
    public int seen;

    [Simulate]
    void Watch()
    {
        seen = target.health;
        seen += target.GetComponent<Body>().mass;
    }
}
