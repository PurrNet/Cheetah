using PurrNet.Cheetah;

// Joined below with no [Flags]: the fix marks it
[System.Flags]
public enum Doors { Front = 1, Back = 2, Side = 4 }

namespace Castle
{
    /// <summary>Which towers stand.</summary>
    [System.Flags]
    [System.Serializable]
    public enum Towers { North = 1, South = 2 }

    // Stored as what the simulation stores no enum as, with members an int holds: the fix stores it as one
    public enum Banner : int { Red, Gold }

    // ...and one with a member an int doesn't hold has no such fix: it stays as it is written
    public enum Reach : long { Near, Past = 5000000000 }
}

public struct Keep : IComponent
{
    public Castle.Reach reach;
    public Doors doors;
    public Castle.Towers towers;
    public Castle.Banner banner;
}

public static class Siege
{
    [Simulate]
    static void Breach(ref Keep keep)
    {
        keep.doors |= Doors.Back;
        if (keep.towers.HasFlag(Castle.Towers.North)) keep.towers &= ~Castle.Towers.North;
    }
}
