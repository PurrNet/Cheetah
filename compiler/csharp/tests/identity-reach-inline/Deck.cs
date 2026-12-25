using PurrNet.Cheetah;

// What the Hand draws from: each method changes the deck and gives a value
public class Deck : SimulatedIdentity
{
    public int left = 100;
    public Card top, spare;
    public CardArt art;             // None here: the fixture's build has no assets
    public int shown;

    // What is left after the card taken
    public int Draw()
    {
        left -= 1;
        return left;
    }

    public bool Reserve()
    {
        if (left <= 0)
            return false;
        left -= 1;
        return true;
    }

    // What is left after the card taken, none where that is even
    public int? Peel()
    {
        left -= 1;
        if (left % 2 == 0)
            return null;
        return left;
    }

    // Its art, a ScriptableObject's asset, as it counts the showing
    public CardArt Show()
    {
        shown++;
        return art;
    }

    // The top card, none at first, the spare from then
    public Card Pick()
    {
        var was = top;
        top = spare;
        return was;
    }
}
