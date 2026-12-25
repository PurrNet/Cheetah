using System;
using PurrNet.Cheetah;

public partial class Combatant : SimulatedIdentity
{
    public int hp = 3;
    public int cheers;
    public int seenAfter;
    public event Action<Combatant> Died;
    public event Action<int> Hurt;

    [Simulate]
    void Update()
    {
        if (hp <= 0) return;
        hp -= 1;
        Hurt?.Invoke(hp); // expect: PCS0920 PCS0936
        if (hp == 0)
        {
            Died?.Invoke(this); // expect: PCS0920 PCS0936
            seenAfter = TurnManager.order;
        }
    }

    public void Cheer(int by)
    {
        cheers += by;
        TurnManager.order = TurnManager.order * 10 + 3;
    }
}
