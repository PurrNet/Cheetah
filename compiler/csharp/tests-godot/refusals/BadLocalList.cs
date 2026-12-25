using System.Collections.Generic;
using PurrNet.Cheetah;

public struct NativeHitRecord
{
    public ulong Msec { get; set; } // expect: PCS0300
}

public partial class BadLocalList : SimulatedIdentity
{
    [Local] public List<NativeHitRecord> History = new List<NativeHitRecord>();
    [Local] public int Count;

    [View, Native]
    void ShowCount() => Count = History.Count;
}
