using PurrNet.Cheetah;

// Implements IMixed beside plain C#'s Paper, and the generic IHold<int>; its own code calls both
public class Slate : SimulatedIdentity, IMixed, IHold<int>
{
    public int marks, kept;

    public void Mark() => marks++;

    public void Hold(int value) => kept = value;

    [Simulate]
    void Tick()
    {
        Mark();
        Hold(marks);
    }
}
