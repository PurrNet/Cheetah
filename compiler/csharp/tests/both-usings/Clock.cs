using PurrNet.Cheetah;
using UnityEngine;

// The static spelling beside them: `using PurrNet.Cheetah.Builtins;` inside the namespace, read before the file's
// usings, makes Time, Random and Debug Purr's in this namespace alone, and the class above keeps Unity's.
namespace Clocks
{
    using PurrNet.Cheetah.Builtins;
    using static PurrNet.Cheetah.Match;

    public struct Hand : IComponent
    {
        public float angle;
        public int ticks;
    }

    public struct Main : IScene { }

    public static class Clock
    {
        [On<Events.EarlySpawned>, With<Main>]
        static void Setup(Events.EarlySpawned spawned)
        {
            Spawn(new Hand());
            var target = Spawn(new Launcher()).GetComponent<Launcher>();
            Spawn(new Launcher { muzzle = target.transform });
        }

        [Simulate]
        static void Turn(ref Hand hand, in Time time)
        {
            hand.angle += 6 * time.dt;
            hand.ticks += 1;
            if (Random.Range(0, 60) == 0) Debug.Log($"tock {hand.ticks}");
        }
    }
}
