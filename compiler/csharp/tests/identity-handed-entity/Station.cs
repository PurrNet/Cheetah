using PurrNet.Cheetah;

// Hands other objects' Bags to functions, each call in the Edit of that Bag's entity
public class Station : SimulatedIdentity
{
    public Bag bag, store, trash;
    public Recipe recipe;
    public Ledger ledger = new Ledger();
    public int ticks, heard;

    [Simulate]
    void Work()
    {
        ticks++;
        if (bag != null)
            Helper.Through(bag, 1);
        if (store != null)
        {
            ledger.Charge(store, 3);
            Take(store);
            Helper.Fill(store, 1);
        }
        if (recipe != null && bag != null)
            recipe.Consume(bag);
        if (ticks == 3 && trash != null)
            Helper.Discard(trash);
    }

    // The Station's own method handed one
    void Take(Bag from) => from.Remove(2);

    // An Emptied sent to the Station's entity: none is
    [On<Emptied>]
    void Heard(Emptied emptied) => heard += emptied.by;
}
