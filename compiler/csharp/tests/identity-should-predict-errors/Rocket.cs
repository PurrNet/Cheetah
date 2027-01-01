using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;

public partial class Rocket : SimulatedIdentity
{
    public int fuel;
    public List<int> parts = new List<int>();
    [Command] public void Refuel([Sender] PlayerID sender = default) { fuel = 3; }
    [ViewCall] public void Flash() { }
}
