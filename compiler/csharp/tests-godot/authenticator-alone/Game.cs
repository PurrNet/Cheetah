// An attribute that only names an authenticator, which the package runs: it is all of the game's settings, so it is
// written as an empty block, and Godot's Project Settings > Cheetah give way to it (purr_build_csharp.gd)
using System.Threading.Tasks;
using PurrNet.Cheetah;

[assembly: Settings(authenticator = typeof(Door))]

public struct Main : IScene { }

public class Door : MatchAuthenticator<string>
{
    protected override Task<string> GetClientPayload() => Task.FromResult("open");
    protected override Task<AuthenticationResult> ValidateClientPayload(string said) => Task.FromResult(AuthenticationResult.Accept(said));
}
