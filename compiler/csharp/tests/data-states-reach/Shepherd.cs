using PurrNet.Cheetah;

// Has a fear of its own, as the cat has: what it hands the cat to changes the cat's
public class Shepherd : Animal
{
    public Cat cat;
    public int heard;

    [Simulate]
    void Tick()
    {
        if (cat == null)
            return;
        Sheepdog.Bark(cat);
        heard = FearOf(cat);
    }

    int FearOf(Cat of) => of.fear;
}

public static class Sheepdog
{
    public static void Bark(Cat at) => at.fear += 100;
}
