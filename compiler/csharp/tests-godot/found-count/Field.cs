using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Field : SimulatedIdentity2D
{
    public int Rocks;
    public bool Crowded;
    [Export] public Rock Chosen;
    public bool HasSelection;
    public bool SawLiveRow;
    public int SelectedSize;

    [Simulate]
    void Count()
    {
        Rocks = FindAll<Rock>().Count;
        if (FindAll<Rock>().Count > 3)
            Crowded = true;
    }

    [Simulate]
    void CheckPresence() => HasSelection = Chosen.Alive;

    [Simulate]
    void CheckSelection()
    {
        if (Chosen.Alive) SelectedSize = Chosen.Size;
    }

    [Simulate]
    void CheckRows()
    {
        foreach (var rock in FindAll<Rock>())
            SawLiveRow = rock.Alive;
    }
}
