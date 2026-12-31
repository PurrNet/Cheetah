using System.Collections.Generic;
using System.Linq;
using Godot;
using PurrNet.Cheetah;

// Ordinary C# a game writes: the last character of a text, a part of a Rect2, a list's first by an order
public partial class Forms : SimulatedIdentity
{
    public List<string> Names = new List<string>();
    public string First = "";
    public string Text = "abc";
    public char Last;
    public Rect2 Area;
    public Rect2[] Areas = new Rect2[3];
    public bool Done;

    // What Godot prints of several values has nothing between them, and a number is no sum
    [Simulate]
    void Printed()
    {
        int hits = 2;
        int? best = hits > 1 ? hits : null;
        GD.Print(hits);
        GD.Print(hits, hits + 1);
        GD.Print("hits: ", hits, hits > 1 ? " several" : " one");
        GD.Print(Position, best);
        GD.Print($"{hits} hits");
        GD.Print();
        GD.PrintS("at", Position, hits);
        GD.PrintT(hits, "hits");
        GD.PrintRich("[b]", hits);
        GD.PrintErr(hits);
        GD.PushError("lost ", hits);
        GD.PushWarning($"{hits} left");
    }

    [Simulate]
    void Read()
    {
        First = Names.OrderBy(n => n).FirstOrDefault() ?? "";
        if (Text.Length > 0) Last = Text[^1];
        Text = Names.FirstOrDefault() ?? string.Empty;
        var built = new System.Text.StringBuilder();
        built.Append(First);
        if (built.Length > 0) Last = built[^1];
    }

    // `is` with a value's own type, and Godot's own names for the parts of one
    [Simulate]
    void Asked()
    {
        if (Text.Length is int count && count > 2) Text = "";
        if (Area is Rect2 whole) Areas[0] = whole;
        if (Position is Vector3 { X: > 2f, Y: var up }) Last = up > 1f ? 'a' : 'b';
        if (Quaternion is { W: > 0.5f }) Last = 'c';
    }

    [Simulate]
    void Parts()
    {
        Area.Position = new Vector2(1f, 2f);
        Area.Size += new Vector2(1f, 0f);
        Area.End = Vector2.One;
        Areas[1].Position = Area.End;
        Areas[1].Size += Vector2.One;
    }

    [On<Events.Spawned>]
    async void Waits()
    {
        await ToSignal(GetTree().CreateTimer(0.5), SceneTreeTimer.SignalName.Timeout);
        Done = true;
    }
}
