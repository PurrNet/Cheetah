// The screen, as far as the lowering's tests name it: what the simulation's code asks of the player's camera and screen
// is worked out by Unity on the player's machine and sent as the player's input (Lowering/Lowerer.Identity.Screen.cs).
// Nothing here is a screen. Unity's Ray is in UnityEngine.Physics.cs; what the generated sampler is hooked up with as
// the game loads is in Scripting/UnityEngine.Loading.cs.

namespace UnityEngine
{
    public static class Screen
    {
        public static int width => 1920;
        public static int height => 1080;
        public static float dpi => 96;
    }
}
