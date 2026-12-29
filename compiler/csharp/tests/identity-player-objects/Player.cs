using PurrNet;
using PurrNet.Cheetah;

public class Player : SimulatedPlayerIdentity<Player>
{
    public int number;
    public int coins;
    public int visits;
    public int taxed;

    // On the player's own object, and compared with who sent it
    [Command]
    public void Tip(int coins, [Sender] Player from = null)
    {
        if (from == null || from == this) return;
        from.coins -= coins;
        this.coins += coins;
    }
}
