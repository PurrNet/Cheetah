using PurrNet.Cheetah;

// What the match keeps, and in another file (Toll.Saved.cs) what only plain C# does with it
public partial struct Toll : ISingleton
{
    public int paid;
}
