using PurrNet.Cheetah;

class Wrong
{
    [Native] static int[] Data() => new int[1]; // expect: PCS0499
    [Native] static void Text(string s) { } // expect: PCS0499
    [Native] static void ByRef(ref int n) { n++; } // expect: PCS0499
    [Native] static void Generic<T>(T value) { } // expect: PCS0009
    [Native] void Instance() { } // expect: PCS0009
}
