using PurrNet.Cheetah;

public class Scale : SimulatedIdentity
{
    public Beast pal, none;
    public Pup pup;
    public Crate crate;
    public int all, legs, one, asked, missing, fields, through;
    public int worth, rank, twice, everyWorth, worthThrough, most, half;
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

    // ...and those that turn on the class by what they read and call
    [Simulate]
    void Worths()
    {
        if (pal == null)
            return;
        worth = pal.Worth; // expect: PCS0938
        rank = pal.Rank;
        twice = pal.Twice();
        most = pal.MaxHp;
        half = pal.Half;
        IHeavy heavy = pal, other = crate;
        worthThrough = heavy.Worth + other.Worth * 1000;
        everyWorth = 0;
        foreach (var beast in FindAll<Beast>()) // expect: PCS0938
            everyWorth += beast.Worth;
    }

    // One that's destroyed in its second tick: `default` and `{ }` ask whether it's there, as null does
    public Beast passing;
    public int there, gone;

    [Simulate]
    void Passing()
    {
        IHeavy heavy = passing;
        if (passing != default) there++;
        if (passing is { }) there++;
        if (heavy != default) there++;
        if (heavy is { }) there++;
        if (passing == default) gone++;
        if (passing == default(Beast)) gone++;
        if (passing is not { }) gone++;
        if (heavy == default) gone++;
        if (there == 8 && gone == 0) Destroy(passing.gameObject); // expect: PCS0938
    }
}
