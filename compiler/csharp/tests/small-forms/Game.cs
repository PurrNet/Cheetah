// Small forms that C# takes, each a line or two of the Board's: raw text, `a[1..3]`, two methods of one name, a cast whose
// object is changed, a loop that changes the lists its structs hold, and so on. The Pack's are loops over pairs, dictionaries
// asked inside a query, and `?.` compared.
// compiler/tests/e2e/small_forms_test.c runs it, and has what C# itself answers.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Small forms", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Board());
        Spawn(new Pack(), new Transform { localPosition = new float3(3, 0, 0) });
    }

    [Simulate]
    static void Charge(ref Toll toll) => toll.paid += 2;
}
