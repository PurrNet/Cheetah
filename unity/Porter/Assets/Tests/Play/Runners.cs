using PurrNet.Cheetah.Unity;
using UnityEngine;

namespace Porter.Tests
{
    // The runner of a match a test plays, as one of a scene: its Tick Rate is set before it starts the game
    static class Runners
    {
        public const int TickRate = 50;

        public static PurrRunner Make(string name = "Purr")
        {
            var made = new GameObject(name);
            made.SetActive(false);
            var runner = made.AddComponent<PurrRunner>();
            runner.tickRate = TickRate;
            made.SetActive(true);
            runner.Request(PurrRequest.Start);
            return runner;
        }
    }
}
