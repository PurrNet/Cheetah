using System;
using System.Threading.Tasks;

namespace PurrNet.Cheetah.Unity
{
    // The game's check of who joins (its MatchAuthenticator, which `[assembly: Settings(authenticator = ...)]` or Project
    // Settings names), as this assembly calls it: it doesn't reference the API the class derives from
    // (Runtime/CSharp/PurrAuthenticators.cs sets these).
    internal static class PurrAuthentication
    {
        // The class's name, or null for a game that names none: anyone who has the game may join
        internal static Func<string> Name;
        // The joining machine's half
        internal static Func<Task<byte[]>> Prove;
        // The host's: who the player is, or null and what it reads
        internal static Func<byte[], Task<(string account, string message)>> Check;

        internal static string Named => Name?.Invoke();

        // The editor's: the class's full name in Project Settings > PurrNet Cheetah > Match (Editor/PurrMatchSettings.cs)
        internal static Func<string> FindProject;

        // The class Project Settings names, or "". A player's build says it as its first scene wakes: none before
#if UNITY_EDITOR
        internal static string Project => FindProject?.Invoke() ?? "";
#else
        internal static string Project => PurrBuilt.Authenticator ?? "";
#endif
    }

    // A network that finds out who a player is before the match hears of it: PurrNet's connection, whose
    // NetworkManager has an authenticator. The match asks no one of its own then, and one it gives the same number
    // again is the same player of the match.
    public interface IPurrNetworkAuthentication
    {
        bool Authenticates { get; }
    }
}
