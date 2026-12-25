using PurrNet.Cheetah;

[assembly: Settings(title = "Prefabs, run", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

[System.Serializable]
public struct Wave
{
    public Enemy what;
    public int count;
}
