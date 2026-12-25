using PurrNet.Cheetah;
public static class Indirect
{
    [Native] static float Scale(float x) => x * 2f;
    public static System.Func<float, float> Wrong() => Scale; // expect: PCS0499
    public static System.Func<float, float> Right() => x => Scale(x);
}
