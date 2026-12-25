using PurrNet.Cheetah;

// A field of Player's type that it makes from: a Prefab<Player>, which names Assets/Player.prefab, whose root the bake
// writes through the alias PurrGame.Player.Type (it was "no prefab has 'Player' at its root, so a
// Prefab<Player> could name none")
public class Arena : SimulatedIdentity
{
    public Player playerPrefab;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        Instantiate(playerPrefab);
    }
}
