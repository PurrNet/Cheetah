// These tests load a scene and then make its runner themselves, so the package doesn't make one as the scene loads
// (PurrRunner.LaterRunners), which it does in a game.

using PurrNet.Cheetah.Unity;
using UnityEngine;

namespace MatchTransportTests
{
    static class OwnRunners
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.BeforeSceneLoad)]
        static void Take() => PurrRunner.LaterRunners = false;
    }
}
