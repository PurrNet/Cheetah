using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "ViewsAndLocal", tickRate = 60)]

public struct Main : IScene { }
public struct Damaged : IEvent { public int Amount; }
public enum Blow { Light, Last }

// A static [ViewCall], which any simulated code calls and no node plays
public static partial class Scoreboard
{
    [ViewCall, Verified]
    public static void Flash(int hits) => GD.Print($"{hits} hits");

    // Text is handed too, as the call had it
    [ViewCall]
    public static void Say(string words, string by = "the crowd") => GD.Print($"{by}: {words}");
}

public partial class Fighter : SimulatedIdentity
{
    public int Hp = 100;
    public string Title = "Fighter";
    public static int Hits;
    public struct HitRecord { public ulong Msec { get; set; } }
    [Local] public List<HitRecord> History = new List<HitRecord>();
    [Local] float flash;
    [Local] public static int HitsShown; // This machine's own, so plain C# clears it as it likes (PCS0506 is the match's)

    [Export] Label hpLabel;
    [Export] AudioStreamPlayer3D hitSound;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Fighter { Hp = 100 });
    }

    [Command]
    public void TakeHit(int amount, [Sender] PlayerID sender = default)
    {
        Send(new Damaged { Amount = amount });
    }

    [On<Damaged>]
    void ApplyDamage(Damaged d)
    {
        Hp -= d.Amount;
        Hits += 1;
        View(() => hitSound.Play());
        View(verified: true, () => GD.Print($"confirmed {d.Amount}"));
        PlayHit(d.Amount, Hp <= 0 ? Blow.Last : Blow.Light);
        Scoreboard.Flash(Hits);
        string cry = Title + " takes " + d.Amount;
        View(() => hpLabel.Text = cry);                       // text a View's lambda reads, as this line has it
        Scoreboard.Say(cry);
        Shout(Title, d.Amount);
    }

    // A [ViewCall]: a call of it from simulated code is a View, written once at the method
    [ViewCall]
    void PlayHit(int amount, Blow blow)
    {
        hitSound.Play();
        flash = blow == Blow.Last ? 1f : amount * 0.01f;
    }

    [ViewCall]
    void Shout(string name, int amount) => hpLabel.Text = name + " -" + amount;

    [On<Damaged>, Local]
    void OnHitLocal(Damaged d)
    {
        History.Add(new HitRecord { Msec = 42UL });
        flash = 0.25f;
    }

    [OnChanged(nameof(Hits)), Local]
    static void CountHits() => HitsShown += 1;

    public void ClearHits() => HitsShown = 0;

    // The match's clock, as of the tick this machine shows
    [OnChanged(nameof(Hp)), Local]
    void LogHp() => GD.Print($"{Match.Tick}: {Hp}");

    [View]
    void ShowClock()
    {
        if (hpLabel != null)
            hpLabel.Text = $"{Match.Time:0.0}s, {Match.Tick}, {Match.DeltaTime}, {Match.TimeScale}";
    }

    [View]
    void ShowHp()
    {
        if (hpLabel != null)
            hpLabel.Text = IsOwner ? $"You: {Hp}" : $"{Hp}";
        if (flash > 0f)
            flash -= (float)GetProcessDeltaTime();
    }
}
