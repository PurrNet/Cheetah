using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

namespace Game;

public abstract partial class Skin : Resource { [Export] public Texture2D Icon; }

public partial class Paint : Skin { [Export] public Godot.Collections.Array<Color> Colors; }

// Resources only this machine's code reads: of any class, made and changed as Godot has them, and no data of the match's
public partial class Display : SimulatedIdentity
{
    [Export] public Skin Worn;
    [Export] public Paint[] Paints;
    [Export, Local] public Paint Chosen;
    [Local] public List<Skin> Tried = new();
    public int Turns;

    [Simulate]
    void Step() => Turns++;

    [View]
    void Show()
    {
        if (Chosen == null) Chosen = new Paint { Colors = Paints[0].Colors };
        Chosen.Icon = Worn.Icon;
        Tried.Add(Chosen);
    }
}
