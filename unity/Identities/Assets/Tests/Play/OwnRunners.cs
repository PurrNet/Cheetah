// These tests load a scene and then make its runner themselves, so the package doesn't make one as the scene loads
// (PurrRunner.LaterRunners), which it does in a game. No match starts till one is asked for, so they ask.

using PurrNet.Cheetah.Unity;
using UnityEngine;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    static class OwnRunners
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.BeforeSceneLoad)]
        static void Take() => PurrRunner.LaterRunners = false;

        // The runner a scene with simulated classes gets, as Play begins with it open, and a match in it, as the
        // game's own code starts one
        internal static void Play()
        {
            PurrIdentities.RunnerForOpenScenes();
            var runner = Object.FindAnyObjectByType<PurrRunner>();
            // PURR_SEPARATE_THREAD=1 runs these tests with the simulation on its own thread
            if (runner != null && System.Environment.GetEnvironmentVariable("PURR_SEPARATE_THREAD") == "1") runner.separateThread = true;
            if (runner != null) runner.Request(PurrRequest.Start);
        }
    }
}
