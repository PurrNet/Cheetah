using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class User : SimulatedIdentity
{
    public int Ticks, Before, Made, Changed, There, Found, Later, Seen;
    public Plain Target;
    public Shield Kept;

    [Simulate]
    void Uses()
    {
        if (Ticks++ > 0) return;
        Before = HasComponent<Shield>() ? 1 : 0;
        var shield = AddComponent<Shield>();
        Made = shield.Power;
        shield.Power = 7; // expect: PCS0906
        shield.Boost(3);
        Changed = shield.Power;
        if (GetComponent<Shield>() != null) There += 10;
        if (HasComponent<Shield>()) There += 100;
        if (TryGetComponent(out Shield one)) Found = one.Power;
        GetComponent<Shield>().Power++; // expect: PCS0906
        Later = GetComponent<Shield>().Power;
    }

    // The one it has, or a new one
    [Simulate]
    void Either()
    {
        var shield = GetComponent<Shield>() ?? AddComponent<Shield>();
        shield.Power++;
        if (Kept == null) Kept = AddComponent<Shield>();
        Kept.Power++;
    }

    [Simulate]
    void Others()
    {
        if (Target == null) return;
        Target.AddComponent<Shield>().Power = 4; // expect: PCS0906
        Seen = Target.GetComponent<Shield>().Power;
        var made = Spawn(new Plain { Id = 3 }).GetComponent<Plain>();
        var on = made.AddComponent<Shield>();
        on.Power = 12;
        Seen += made.GetComponent<Shield>().Power;
    }

    [Simulate]
    void Struct()
    {
        if (Ticks > 1 || Target == null) return;
        AddComponent(new Energy { Left = 7 });
        Found = GetComponent<Energy>().Left;
        if (TryGetComponent(out Energy energy)) energy.Fill(2);
        Later = GetComponent<Energy>().Left;
        Target.AddComponent(new Energy { Left = 4 });
        Seen = Target.GetComponent<Energy>().Left;
    }
}
