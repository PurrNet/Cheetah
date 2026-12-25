// `Match.deltaTime`, `Match.fixedDeltaTime` and `Match.time` in a static method: the tick's, as inside an identity.
// With `using PurrNet.Cheetah.Builtins;` the bare name is Purr's Time, which has them as statics; `dt`, `tick` and `t` stay
// the fields of a `Time` parameter. (A file that has `using UnityEngine;` too writes which Time it means, as C# asks.)

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;

public static class Clock
{
    [Simulate]
    static void Count(ref Score score)
    {
        score.elapsed += Match.deltaTime;
        score.elapsed += Match.fixedDeltaTime;
        score.now = Match.time;
    }

    // Both in one method: the parameter is the one clock
    [Simulate]
    static void Both(ref Score score, in Time time)
    {
        score.elapsed += time.dt - Match.deltaTime;
        score.points += time.tick;
    }

    // A function that reads the clock is handed it by its callers
    static float Step(float speed) => speed * Match.deltaTime;

    [Simulate]
    static void Called(ref Score score) => score.elapsed += Step(2);
}
