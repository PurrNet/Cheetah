// A game that checks who joins it: the authenticator is plain C# that the package runs, and the simulation's settings
// are the rest, so a game with one and a game without are one simulation.
using System.Collections.Generic;
using System.Net.Http;
using System.Threading.Tasks;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Arena", authenticator = typeof(StoreAuth), maxPlayers = 4)]

public class StoreAuth : MatchAuthenticator<string>
{
    static readonly HttpClient http = new HttpClient();
    readonly Dictionary<string, string> known = new Dictionary<string, string>();

    protected override Task<string> GetClientPayload() => Task.FromResult(Application.version);

    protected override async Task<AuthenticationResult> ValidateClientPayload(string ticket)
    {
        if (!known.TryGetValue(ticket, out var account))
            known[ticket] = account = await http.GetStringAsync("https://example.com/" + ticket);
        return account.Length > 0 ? AuthenticationResult.Accept(account) : AuthenticationResult.Deny("Sign in first.");
    }
}

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Match.Spawn(new Mover());
}
