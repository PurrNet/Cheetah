using System.Collections.Generic;
using PurrNet.Cheetah;

public class BadChanged : SimulatedIdentity
{
    public static int count;
    public float heat;
    public string label = "";
    public List<int> history = new List<int>();
    [Local] public float clientOnly;

    [OnChanged("missing")] // expect: PCS0555
    void BadMissing() { }

    [OnChanged(nameof(clientOnly))] // expect: PCS0555
    void BadLocal() { }

    [OnChanged(nameof(label))] // expect: PCS0555
    void BadString() { }

    [OnChanged(nameof(history))] // expect: PCS0555
    void BadList() { }

    [OnChanged(nameof(count))] // expect: PCS0555
    void BadStaticMismatch() { }

    [OnChanged(nameof(heat))]
    void BadType(int wrong) { } // expect: PCS0555

    [OnChanged(nameof(heat))]
    void BadTooMany(float a, float b, float c) { } // expect: PCS0555

    [OnChanged(nameof(heat))]
    void BadRef(ref float v) { } // expect: PCS0555

    [OnChanged(nameof(heat)), Verified] // expect: PCS0555
    void BadVerifiedWithoutLocal() { }

    [OnChanged(nameof(heat)), Local]
    void BadLocalType(bool wrong) { } // expect: PCS0555
}
