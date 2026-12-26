using PurrNet.Cheetah;

// Puts itself in its player's field, as the Inspector would
public class Blade : SimulatedIdentity
{
    public Player player;
    public bool up;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        if (player == null) return;
        if (up) player.up = gameObject;
        else player.down = gameObject;
    }
}
