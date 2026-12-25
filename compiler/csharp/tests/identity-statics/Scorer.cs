using PurrNet.Cheetah;

// Another class reaches the manager through `Instance`: a read through the World of the entity the static names, and
// a change an Edit of it
public class Scorer : SimulatedIdentity
{
    public int seen;
    public Creep marked;

    [Simulate]
    void Read()
    {
        if (Manager.Instance == null) return;
        seen = Manager.Instance.score;
        if (seen == 3) entity.Send(new Paid());
    }

    [Simulate]
    void Score()
    {
        Manager.Instance.AddScore(1); // expect: PCS0938
    }

    // A method of another entity's class that changes statics, called through a reference
    [On<Paid>]
    void Paid(Paid paid)
    {
        if (marked != null) marked.Reward();
    }

    // An event of the match's own, heard by every Scorer: the singleton is the handler's to pass on
    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined joined)
    {
        seen = Bank.Money;
        Bank.Lives += 1;
    }
}
