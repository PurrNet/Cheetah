using System.Linq;
using PurrNet;
using PurrNet.Cheetah;

public class Shop : SimulatedIdentity
{
    public int sold;
    public int strangers;
    public int players;    // How many the last tick found
    public int order;      // Their numbers, as digits, the oldest first
    public int richest;
    public Player last;    // Who bought last

    [Command]
    public void Buy(int price, [Sender] Player buyer = null)
    {
        if (buyer == null)
        {
            strangers++;
            return;
        }
        if (buyer.coins < price) return;
        buyer.coins -= price;
        last = buyer;
        sold++;
    }

    // Beside the sender's PlayerID, whose object it is
    [Command]
    public void Give(PlayerID to, int coins, [Sender] PlayerID sender = default, [Sender] Player giver = null)
    {
        if (giver == null || sender == to || !Player.TryGetPlayer(to, out var taker)) return;
        giver.coins -= coins;
        taker.coins += coins;
    }

    // An object's owner is asked where it is looked for: it is the new owner's from the next tick
    [Command]
    public void Trade(PlayerID to, [Sender] Player mine = null)
    {
        if (mine != null) mine.GiveOwnership(to);
    }

    [Command]
    public void Quit([Sender] Player mine) => Destroy(mine.entity);

    // A command that never names its sender's object looks for none
    [Command]
    public void Ring([Sender] Player who = null) => sold += 100;

    [Simulate]
    void Count()
    {
        players = Player.allPlayers.Length;
        order = 0;
        foreach (var player in Player.allPlayers) order = order * 10 + player.number;
        richest = players > 0 ? Player.allPlayers.Max(p => p.coins) : 0;
    }

    // A method of the game's own that says whether it found one, as TryGetPlayer does
    bool TryRichest(out Player found)
    {
        found = null;
        foreach (var player in Player.allPlayers)
            if (found == null || player.coins > found.coins) found = player;
        return found != null;
    }

    [Simulate]
    void Tax()
    {
        if (!TryRichest(out var rich)) return;
        rich.taxed++;
    }

    [Simulate]
    void Visit()
    {
        foreach (var player in Player.allPlayers) player.visits++;
        var all = Match.AllPlayers<Player>();
        if (all.Length > 0) all[0].visits += 100;
    }
}
