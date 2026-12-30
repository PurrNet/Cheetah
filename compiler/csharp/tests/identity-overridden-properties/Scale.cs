using PurrNet.Cheetah;

public class Scale : SimulatedIdentity
{
    public Beast pal, none;
    public Pup pup;
    public Crate crate;
    public int all, legs, one, asked, missing, fields, through;
    public float height, asHigh;

    [Simulate]
    void All()
    {
        all = legs = 0;
        foreach (var beast in FindAll<Beast>())
        {
            all += beast.Weight;
            legs += beast?.Legs ?? 100;
        }
    }

    [Simulate]
    void One()
    {
        if (pal != null)
        {
            one = pal.Weight;
            height = pal.Height;
        }
    }

    // Each in a method that reads nothing else of a Beast
    [Simulate]
    void Asked() => asked = pal?.Weight ?? -1;

    [Simulate]
    void AsHigh() => asHigh = pal?.Height ?? -1;

    [Simulate]
    void Missing() => missing = none?.Weight ?? -1;

    // A field and a property of the class above the reference's
    [Simulate]
    void Fields() => fields = (pup?.size ?? 0) * 10 + (pup?.Paws ?? 0);

    [Simulate]
    void Through()
    {
        IHeavy heavy = pal, other = crate;
        through = 0;
        if (heavy != null)
            through += heavy.Weight;
        if (other != null)
            through += other.Weight * 100;
    }
}
