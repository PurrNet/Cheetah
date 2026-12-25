using PurrNet.Cheetah;

[assembly: Settings(title = "Prefabs", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

// A struct of the game's keeps a prefab as an identity's field does
[System.Serializable]
public struct Wave
{
    public Enemy what;
    public int count;
}
