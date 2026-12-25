using PurrNet.Cheetah;
using UnityEngine.Events;

// The publisher, whose UnityEvents the Inspector wires listeners to in the scene
public partial class Health : SimulatedIdentity
{
    public int ticks;
    public UnityEvent onDeath;
    public UnityEvent<int> onHit;
    public UnityEvent onClicked; // Raised by plain C# alone: its listeners stay Unity's

    [Simulate]
    void Update()
    {
        ticks += 1;
        onHit.Invoke(ticks); // expect: PCS0923 PCS0936
        // Code's listeners go, the Inspector's stay
        if (ticks == 2) onHit.RemoveAllListeners();
        if (ticks == 3) onDeath.Invoke(); // expect: PCS0920 PCS0936
        // A new UnityEvent has no listener, the Inspector's none either
        if (ticks == 4)
        {
            onDeath = new UnityEvent(); // expect: PCS0920
            onDeath.Invoke(); // expect: PCS0920 PCS0936
        }
    }

    public void Click()
    {
        onClicked.Invoke();
    }
}
