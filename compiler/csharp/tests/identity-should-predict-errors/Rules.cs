using PurrNet;
using PurrNet.Cheetah;

public static class Rules
{
    [ShouldPredict] static bool Nothing(PlayerID player) => true; // expect: PCS0620
    [ShouldPredict] static bool OnlyWorld(World world, PlayerID player) => true; // expect: PCS0620
    static void Outer() { [ShouldPredict] bool Inner(PlayerID player) => true; } // expect: PCS0039
}
