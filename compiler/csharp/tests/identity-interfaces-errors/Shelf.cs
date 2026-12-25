using System.Collections.Generic;
using PurrNet.Cheetah;

// Interfaces of the game's the simulation doesn't reach entities through, each held in a field and reached on a line
// that only shows. One no class implements, or plain C# alone, is another object's code, a shown line's to call; one
// a simulated class implements would run that class's code as plain C#, and is refused with what to write.
public interface INobody { void Ping(); }               // No class implements it
public interface IPaper { void Fold(); }                // Plain C# alone
public interface IMixed { void Mark(); }                // A simulated class and plain C#
public interface IHold<T> { void Hold(T value); }       // Generic, implemented by a simulated class
public interface IShown { void Show(); }                // A simulated class and an asset (Board.cs, Poster.cs)
public interface IPinned { void Pin(); }                // An asset alone

public class Paper : IPaper, IMixed
{
    public void Fold() { }
    public void Mark() { }
}

public partial class Shelf : SimulatedIdentity
{
    public INobody nobody;
    public IPaper paper;
    public IMixed mixed;
    public IHold<int> held;
    public List<IPaper> papers = new List<IPaper>();
    public IShown shown;
    public List<IPinned> pins = new List<IPinned>();
    public int ticks;

    [Simulate]
    void Tick()
    {
        ticks += 1;
        nobody.Ping(); // expect: PCS0548
        paper.Fold(); // expect: PCS0548
        mixed.Mark(); // expect: PCS0547
        held.Hold(ticks); // expect: PCS0547
        papers[0].Fold(); // expect: PCS0547
        shown.Show(); // expect: PCS0547
        pins[0].Pin(); // expect: PCS0547
    }
}
