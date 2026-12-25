using PurrNet.Cheetah;

namespace Identities
{
    // A singleton of the match's that is a struct of the game's own C#, two fields of it this machine's ([Local]).
    // Plain C# reads it whole through the runner (runner.Get<Tally>()): its match field from the match, its local
    // fields from its local part. And it writes the local fields there (runner.Set), which Tallies.purr's view
    // reads and answers. No class or data struct of purr's stands for it in Unity: the runner lays the game's own
    // struct over the schema's type by its fields' names, and knows a local field by its [Local]
    public struct Tally : ISingleton
    {
        public int ticks;          // The match's: Tallies.purr counts the ticks
        [Local] public int marked; // This machine's: plain C# writes it
        [Local] public int echoed; // ...and the view writes this one from it
    }

    // A local singleton that is a struct of the game's own C#: this machine's as a whole ([Local] on it), which
    // plain C# sets and gets through the runner, in a match or not
    [Local]
    public struct Desk : ISingleton
    {
        public int volume; // Plain C# writes it
        public int heard;  // Tallies.purr's view writes this one from it
    }
}
