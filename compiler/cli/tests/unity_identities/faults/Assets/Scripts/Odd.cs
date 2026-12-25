// Values the bake says something of. `flags` is a type Purr has none of, which the lowering passed through once and
// refuses now (PCS0300): this project's facts are kept by hand, and the bake's own errors are what its tests read.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.Mathematics;

public enum Kind { None, First, Second = 5 }

public class Odd : SimulatedIdentity
{
    public Kind mode;
    public bool3 flags;
    public List<long> codes;
    public int fine;
    public string note;
}
