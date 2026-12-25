// The whole class: its fields are a component only development builds have.
using PurrNet.Cheetah;

[Dev] public class GunRange : SimulatedIdentity
{
    public int targets = 3;
    [Simulate] void SetUp() { if (targets == 0) targets = 3; }
}
