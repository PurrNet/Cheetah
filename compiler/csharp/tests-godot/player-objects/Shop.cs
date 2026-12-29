using Godot;
using PurrNet;
using PurrNet.Cheetah;

[assembly: Settings(title = "PlayerObjects", tickRate = 60)]

public struct Main : IScene { }

public partial class Shop : SimulatedIdentity
{
    [Export] public PackedScene PlayerScene;
    public int Sold;
    public int Players;

    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined e)
    {
        if (Match.TryGetPlayer<Player>(e.Player, out _)) return;
        var made = PlayerScene.Instantiate<Player>();
        AddChild(made);
        made.GiveOwnership(e.Player);
    }

    [Command]
    public void Buy(int price, [Sender] Player buyer = null)
    {
        if (buyer == null || buyer.Coins < price) return;
        buyer.Coins -= price;
        Sold++;
    }

    [Simulate]
    void Count()
    {
        Players = Match.AllPlayers<Player>().Length;
        if (Match.TryGetPlayer(OwnerId, out Player mine)) mine.Visits++;
        foreach (var player in Match.AllPlayers<Player>()) player.Visits += 10;
    }

    [View]
    void Show()
    {
        if (Match.TryGetLocalPlayer<Player>(out var me)) GD.Print(me.Coins, " of ", Match.AllPlayers<Player>().Length);
    }
}
