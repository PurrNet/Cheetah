using PurrNet.Cheetah;

// Joins both singletons as it starts (Unity's `Start`): the one made before them finds them as the one made after does
public class Member : SimulatedIdentity
{
    public int joinedManager;
    public int joinedBoard;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        if (Manager.Instance != null)
        {
            Manager.Instance.Join();
            joinedManager = 1;
        }
        if (Board.Instance != null)
        {
            Board.Instance.Join();
            joinedBoard = 1;
        }
    }
}
