// An attribute that names the authenticator alone: a block with nothing in it, which says that the game's settings are
// its C#'s, the defaults, and not those of the project's page in Unity (compiler/cli/unity_match.inc).
using System.Threading.Tasks;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(authenticator = typeof(NameAuth))]

public class NameAuth : MatchAuthenticator<string>
{
    protected override Task<string> GetClientPayload() => Task.FromResult(Application.version);

    protected override Task<AuthenticationResult> ValidateClientPayload(string name) =>
        Task.FromResult(AuthenticationResult.Accept(name));
}

public struct Main : IScene { }

public struct Score : ISingleton
{
    public int points;
}

public static class Game
{
    [Simulate]
    static void Count(ref Score score) => score.points++;
}
