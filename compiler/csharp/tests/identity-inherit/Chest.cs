using PurrNet.Cheetah;

// The overrides call the base's bodies first, and aren't marked again: an override is the kind of method the one it
// replaces is.
public class Chest : Crate
{
    public int gold;

    protected override void Update()
    {
        base.Update();
        gold += 2;
    }

    protected override void Knocked(Knock knock)
    {
        base.Knocked(knock);
        gold += knock.times * 10;
    }
}
