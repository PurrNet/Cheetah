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
    public int handed;     // Whose objects there were right after one changed hands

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

    // An object that changes hands is the new owner's at once, in what the same code asks next, itself or in a method
    [Command]
    public void Swap(PlayerID to, [Sender] Player mine = null)
    {
        if (mine == null) return;
        mine.GiveOwnership(to);
        handed = Theirs();
        if (Player.TryGetPlayer(to, out var theirs)) handed = handed * 10 + theirs.number;
    }

    int Theirs()
    {
        var numbers = 0;
        foreach (var player in Player.allPlayers) numbers = numbers * 10 + player.number;
        return numbers;
    }

    // ...and in what any other code asks from the next tick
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
