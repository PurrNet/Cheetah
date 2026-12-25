using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class C04Coordinator : SimulatedIdentity
{
    public static int StaticTotal;

    public C04Ephemeral EphemeralRef;
    public C04Derived DerivedRef;
    public int FoundCount;
    public int AliveRefTicks;
    public int DeadRefTicks;
    public string Summary = "";
    public List<int> History = new List<int>();
    public Dictionary<string, int> Counts = new Dictionary<string, int>();
    public HashSet<int> Seen = new HashSet<int>();

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new C04Base(), new PurrNet.Cheetah.Builtins.Transform());
        Spawn(new C04Derived(), new PurrNet.Cheetah.Builtins.Transform());
        Spawn(new C04Ephemeral(), new PurrNet.Cheetah.Builtins.Transform());
        Spawn(new C04Coordinator(), new PurrNet.Cheetah.Builtins.Transform());
    }

    [Simulate]
    void Tick()
    {
        int count = 0;
        foreach (var b in FindAll<C04Base>())
        {
            count += 1;
            if (b is C04Derived d && DerivedRef == null)
                DerivedRef = d;
        }
        FoundCount = count;

        if (EphemeralRef == null && DeadRefTicks == 0)
        {
            foreach (var e in FindAll<C04Ephemeral>())
            {
                EphemeralRef = e;
                break;
            }
        }

        if (EphemeralRef != null)
        {
            AliveRefTicks += 1;
            EphemeralRef.Touch();
        }
        else
        {
            DeadRefTicks += 1;
        }

        if (DerivedRef != null && History.Count < 5)
        {
            DerivedRef.Boost(2);
            StaticTotal += 1;
            History.Add(StaticTotal * 10);
            Seen.Add(StaticTotal);
            Counts["total"] = StaticTotal;
            Summary = $"n={StaticTotal}";
        }
    }
}
