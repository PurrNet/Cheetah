using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using Godot;
using PurrNet.Cheetah;

// Session's events, its players, and its calls that say how they went, in plain C#, as a menu has them
public partial class SessionCalls : Node
{
    const int Port = 45878;
    readonly List<string> told = new List<string>();
    string said = "";

    public string Said() => said;
    public string Told() => string.Join("; ", told);

    // What Region says while the runner's status has this one
    string Shown(string region)
    {
        var runner = GetNode("/root/Purr");
        var status = runner.Get("status").AsGodotDictionary().Duplicate();
        status["region"] = region;
        runner.Set("status", status);
        var shown = Session.Region;
        runner.Set("_status_dirty", true); // Its own again
        return shown;
    }

    static string Players() => string.Join(",", Session.Players.Select(p => p.Id));

    void Connected() => told.Add("connected " + Players());
    void Disconnected(DisconnectReason reason, string message) => told.Add($"gone {reason} {message}");
    void RoomChanged(string room) => told.Add("room " + room);
    void Joined(PlayerID player) => told.Add("joined " + player.Id);
    void Left(PlayerID player) => told.Add("left " + player.Id);
    void Host(bool here) => told.Add("host " + here);

    public override void _Ready()
    {
        Session.Connected += Connected;
        Session.Disconnected += Disconnected;
        Session.RoomChanged += RoomChanged;
        Session.PlayerJoined += Joined;
        Session.PlayerLeft += Left;
        Session.HostChanged += Host;
        Play();
    }

    public override void _ExitTree()
    {
        Session.Connected -= Connected;
        Session.Disconnected -= Disconnected;
        Session.RoomChanged -= RoomChanged;
        Session.PlayerJoined -= Joined;
        Session.PlayerLeft -= Left;
        Session.HostChanged -= Host;
    }

    async void Play()
    {
        try
        {
            await Heard();
            Is("a match of its own", Told(), "connected 1");

            var empty = await Session.JoinAsync("  ");
            Is("a join with no code", $"{empty.Ok} {empty.Reason} {empty.Message}", "False Failed Enter the match's code.");

            told.Clear();
            var opened = await Session.OpenAsync(Port);
            Is("a match opened", $"{opened.Ok} {opened.Message}{opened.Room}", $"True 127.0.0.1:{Port}");
            Is("...whose room is told", Told(), $"room 127.0.0.1:{Port}");
            Is("...and read", Session.Room + Session.Region, opened.Room);
            Is("...with a Consensus room's region", Shown("france"), "france");

            told.Clear();
            var failed = await Session.JoinAsync("127.0.0.1:0");
            Is("a join that can't start", $"{failed.Ok} {failed.Reason}{failed.Room}", "False Failed");
            Is("...told of", Told(), "room ; gone Failed " + failed.Message);
            Is("...and nobody is in no match", Players(), "");

            var first = Session.JoinAsync("127.0.0.1:45877");
            await ToSignal(GetTree(), SceneTree.SignalName.ProcessFrame);
            await ToSignal(GetTree(), SceneTree.SignalName.ProcessFrame);
            Is("a join on its way", first.IsCompleted.ToString(), "False");
            var refused = await Session.ConnectToAsync("127.0.0.1", 0);
            Is("a call that's refused", $"{refused.Ok} {refused.Message.Contains("0 is no port")} {first.IsCompleted}", "False True False");
            var second = await Session.JoinAsync("127.0.0.1:0");
            Is("a join another call takes the place of", $"{first.IsCompleted} {first.Result.Ok} {first.Result.Reason} {first.Result.Message}",
                "True False Left Another call took its place.");
            Is("...and that one's own end", $"{second.Ok} {second.Reason}", "False Failed");

            // A handler taken off hears no more
            told.Clear();
            Session.RoomChanged -= RoomChanged;
            Session.Start();
            await Heard();
            Is("a match of its own again", Told(), "connected 1");
            await Session.OpenAsync(Port);
            Is("...with no handler for its room", Told(), "connected 1");
            if (said == "") said = "ok";
        }
        catch (Exception e)
        {
            said = e.ToString();
        }
    }

    async Task Heard()
    {
        while (told.Count == 0) await ToSignal(GetTree(), SceneTree.SignalName.ProcessFrame);
    }

    void Is(string what, string its, string should)
    {
        if (its != should && said == "") said = $"{what}: \"{its}\", and should be \"{should}\"";
    }
}
