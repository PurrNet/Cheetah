using PurrNet;

public class Coin : Pickup
{
    protected override bool Wanted(PlayerID player) => by == player;
}
