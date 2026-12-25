using Godot;
using PurrNet.Cheetah;

public struct Clue : IComponent { public int Digit; }

public partial class Hud : CanvasLayer
{
    // Plain C# reads the match's components as the frame shows them
    public int CountClues() => Match.FindAll<Clue>().Count;
    public int CountNodes() => Match.FindAll<BadCalls>().Count;
    public int Read(BadCalls board) => board.TryGetComponent(out Clue clue) ? clue.Digit : -1;
    public bool Has(BadCalls board) => board?.HasComponent<Clue>() == true;
    public int Read(Entity entity) => entity.GetComponent<Clue>().Digit;
}

// A command is sent where ordinary code calls it, and the code that sends it has to be able to name the method
public partial class BadCalls : SimulatedIdentity
{
    public int Shots;

    [Command, WithOwnership]
    void Shoot([Sender] PlayerID sender = default) => Shots += 1;

    [Command, WithOwnership]
    internal void Reload([Sender] PlayerID sender = default) => Shots = 0;

    [Command, WithOwnership]
    protected void Aim([Sender] PlayerID sender = default) => Shots -= 1;

    public override void _Process(double delta)
    {
        Shoot(); // expect: PGC0008
        this?.Shoot(); // expect: PGC0008
        Aim(); // expect: PGC0008
        Reload();
    }

    [View]
    void Show()
    {
        GD.Print(HasComponent<Clue>());
        if (TryGetComponent(out Clue clue)) GD.Print(clue.Digit);
        Shoot(); // expect: PGC0008
    }
}
