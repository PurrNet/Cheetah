using PurrNet.Cheetah;
using UnityEngine.Events;

// The publisher under Gauge, with a UnityEvent of its own the Inspector wires
public partial class Dial : Gauge
{
    public int turns;
    public UnityEvent<int> onSpin;

    [Simulate]
    void Spin()
    {
        turns += 1;
        if (turns == 2) onSpin.Invoke(turns); // expect: PCS0920 PCS0936
    }
}
