using PurrNet.Cheetah;

public struct Values : ISingleton
{
    public char letter;
    public int bits;
    public float timer;
}

public static class Operators
{
    [Simulate]
    static void Shift(ref Values v)
    {
        v.timer %= 3; // expect: PCS0200
        v.timer = v.timer % 2f; // expect: PCS0200
        v.bits = v.bits >>> 1; // expect: PCS0200
        v.bits >>>= 2; // expect: PCS0200
        v.bits = v.letter++; // expect: PCS0133
        v.bits = 1 + --v.letter; // expect: PCS0133
    }
}
