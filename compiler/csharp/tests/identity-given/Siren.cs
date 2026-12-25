using System;
using PurrNet.Cheetah;

// Raises code that starts a coroutine of the listener's, and code that loops over what it finds
public partial class Siren : SimulatedIdentity
{
    public event Action Rang;
    public Action then;
    public int loud = 2;

    public int Rings() => loud;

    public void Ring()
    {
        Rang?.Invoke(); // expect: PCS0920 PCS0936
        then?.Invoke(); // expect: PCS0936
    }
}
