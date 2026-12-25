using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public class Forge : SimulatedIdentity
{
    public static int alloyBonus;
    public float heat;
    public int transitions;
    [Local] public float lastDelta;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Forge { heat = 10f });
    }

    [Simulate]
    void Step()
    {
        heat += 5f;
        if (heat > 50f) heat = 0f;
    }

    [OnChanged(nameof(heat))]
    void OnHeatChanged(float oldHeat, float newHeat)
    {
        if (newHeat > oldHeat) transitions += 1;
    }

    [OnChanged(nameof(heat))]
    void OnHeatReset(float newHeat)
    {
        if (newHeat == 0f) alloyBonus += 1;
    }

    [OnChanged(nameof(heat))]
    void OnHeatPing()
    {
        transitions += 10;
    }

    [OnChanged(nameof(heat)), Local]
    void OnHeatLocal(float oldHeat, float newHeat)
    {
        lastDelta = newHeat - oldHeat;
    }

    [OnChanged(nameof(heat)), Local, Verified]
    void OnHeatVerified(float newHeat)
    {
        lastDelta = newHeat;
    }

    [OnChanged(nameof(alloyBonus))]
    static void OnBonusChanged(int oldBonus, int newBonus)
    {
        if (newBonus > oldBonus)
        {
            foreach (var f in FindAll<Forge>())
                f.transitions += 100;
        }
    }
}
