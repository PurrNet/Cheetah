using PurrNet.Cheetah;

public static class Fires
{
    [Simulate]
    static void Douse(Burning burning)
    {
        if (burning.Ticks > 40) burning.QueueFree();
    }
}
