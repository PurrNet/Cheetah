using Godot;
using PurrNet.Cheetah;

public interface ICoded { int Value(); }

// A node this method just added, used by any name it has, as any other node is: a thread it costs is said the same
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
        Last = made.Read(); // expect: PCS0902
        ICoded coded = made;
        Last = coded.Value();
        Kept = made;
        Last = Kept.Code; // expect: PCS0902
        if (old != null) Last = old.Code; // expect: PCS0902
    }
}
