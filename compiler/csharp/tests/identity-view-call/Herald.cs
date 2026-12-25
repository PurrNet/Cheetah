// [ViewCall] under a name of the file's own (`using Show = ...ViewCallAttribute;`): a view call as any, played where
// it is declared
using UnityEngine;
using PurrNet.Cheetah;
using Show = PurrNet.Cheetah.ViewCallAttribute;
using Time = PurrNet.Cheetah.Builtins.Time;

public static partial class Herald
{
    [Show] public static void Announce(int round) => PlayerPrefs.SetInt("round", round);

    [Simulate]
    static void Call(in Time time)
    {
        if (time.tick % 8 == 0) Announce(5);
    }
}
