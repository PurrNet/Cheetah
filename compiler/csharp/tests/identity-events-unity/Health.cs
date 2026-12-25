using PurrNet.Cheetah;
using UnityEngine.Events;

// The publisher: two UnityEvents, as a tutorial's health script has them
public partial class Health : SimulatedIdentity
{
    public int hp = 2;
    public int seenAfter;
    public UnityEvent onDeath = new UnityEvent();
    public UnityEvent<int> onHit;
    public UnityEvent<int, int> onChanged;

    [Simulate]
    void Update()
    {
        if (hp <= 0) return;
        hp -= 1;
        onHit?.Invoke(hp); // expect: PCS0920 PCS0936
        onChanged.Invoke(hp, 2); // expect: PCS0920 PCS0936
        if (hp == 0 && onDeath != null)
        {
            onDeath.Invoke(); // expect: PCS0920 PCS0936
            // The line after the raise sees what its listeners changed
            seenAfter = Keeper.order;
        }
    }
}
