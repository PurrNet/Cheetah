using PurrNet.Cheetah;

public class Shelf : SimulatedIdentity
{
    public Stub stub;
    public string Label => $"{stub}";
}
