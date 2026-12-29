using Godot;
using PurrNet.Cheetah;

public interface ICoded { int Value(); }

// A node this method just added, which joins the match at the end of the tick: its fields can be read by any name it has, as
// any other node's, and none of its methods called, which would run before its own OnEarlySpawned
public partial class BadNew : SimulatedIdentity, ICoded
{
    public BadNew Kept;
    public int Code;
    public int Last;
    [Export] public PackedScene Scene;

    public int Read() => Code;
    public int Value() => Code;

    [Simulate]
    void Step()
    {
        var old = Kept;
        var made = Scene.Instantiate<BadNew>();
        made.Code = 4;
        AddChild(made);
        Last = made.Code; // expect: PCS0902
        Last = ((BadNew)made).Code; // expect: PCS0902
        Last = (made as BadNew).Code; // expect: PCS0902
        Last = made.Read(); // expect: PCS0524
        ICoded coded = made;
        Last = coded.Value(); // expect: PCS0524
        Kept = made;
        Last = Kept.Code; // expect: PCS0902
        if (old != null) Last = old.Code; // expect: PCS0902
    }
}
