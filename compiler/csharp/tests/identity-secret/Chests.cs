// Who gets a command where the match hides something: everyone who sees the chest and what of
// it the command's code uses; [Secret] keeps one to the server. And how a command is sent: in a channel, or in none.

using PurrNet;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public enum Lines { Chat }

public struct Main : IScene { }

public struct Lock : IComponent { public int code; }

public class Chest : SimulatedIdentity
{
    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined) => Spawn(new Chest(), new Owner { player = joined.player });

    public int opened;
    public int knocks;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        AddComponent(new Lock { code = 4 });
        var seen = new Visibility();
        seen.Set<Lock>(Audience.Only(owner));
        AddComponent(seen);
    }

    // Everyone who sees the chest runs it
    [Command, Unordered]
    public void Knock([Sender] PlayerID sender = default) => knocks++;

    // Uses the Lock, so it goes to who sees that
    [Command]
    public void Open(int code, [Sender] PlayerID sender = default)
    {
        if (!TryGetComponent(out Lock held)) return;
        if (held.code == code) opened++;
    }

    // Only counts, but what was tried is nobody's business
    [Command, Secret, Channel(Lines.Chat)]
    public void Guess(int code, [Sender] PlayerID sender = default)
    {
        if (code > 0) knocks++;
    }
}
