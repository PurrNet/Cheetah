using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;

public partial class Seat : SimulatedIdentity
{
    [Min(0)] public int Reservations; // expect: PCS0069
}

public struct SecretPass : IComponent
{
    [Min(0)] public int PinCode; // expect: PCS0069
    [Max(9)] public int Attempts; // expect: PCS0069
    [Clamp(0, 3)] public int Level; // expect: PCS0069
}
