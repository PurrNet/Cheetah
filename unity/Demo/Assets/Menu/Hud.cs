// The arena's panel, top left: Host, the address to join, Join, Leave, Restart, and every player's score. Plain C#:
// it reads the simulated classes' fields, asks the session through Session's calls (done as the runner's next frame
// begins), and Restart is the arena's [Command], sent to the server and run on every machine at one tick.

using System.Collections.Generic;
using System.Text;
using PurrNet.Cheetah.Unity;
using UnityEngine;
// The simulation's API has names Unity has too: a file of plain C# takes the ones it uses by name
using Session = PurrNet.Cheetah.Session;

public class Hud : MonoBehaviour
{
    // The address to join, kept for the program's whole run: the arena's scene is the match's, and joining another
    // match loads it again, with a new panel
    public string address { get => typed; set => typed = value; }
    static string typed = "127.0.0.1:5000";

    // What the panel says, kept as text so a test reads what a person would
    public string Status { get; private set; } = "";
    public string Scores { get; private set; } = "";

    readonly List<Player> shown = new List<Player>();
    readonly StringBuilder text = new StringBuilder();

    public void Host()
    {
        var runner = PurrRunner.current;
        if (runner != null && runner.state == PurrSessionState.Offline) Session.Start();
        Session.Open(); // On the UDP Transport's Server Port (5000)
    }

    public void Join() => Session.Join(address.Trim());

    // Out of the match it joined, or closing the one it hosts, and back to a match of its own
    public void Leave()
    {
        Session.Leave();
        Session.Start();
    }

    public void Restart()
    {
        var arena = FindAnyObjectByType<Arena>();
        if (arena != null) arena.Restart();
    }

    void Update()
    {
        Status = Said();
        shown.Clear();
        foreach (var player in SceneObjects.All<Player>())
        {
            if (player.TryGetComponent<PurrEntity>(out var view) && view.showing) shown.Add(player);
        }
        shown.Sort((a, b) => a.number.CompareTo(b.number));
        text.Clear();
        foreach (var player in shown)
        {
            text.Append(Colors.Name(player.number)).Append(player.isOwner ? " (you)" : "")
                .Append(": ").Append(player.score).Append(player.score == 1 ? " point, " : " points, ")
                .Append(player.hp).Append(" hp\n");
        }
        Scores = text.ToString();
    }

    static string Said()
    {
        var runner = PurrRunner.current;
        if (runner == null || !runner.running) return "No game is running.";
        if (runner.network == null) return "PurrNet isn't installed. Run `node unity/demo.mjs setup --purrnet <folder>`.";
        var session = runner.status;
        switch (runner.state)
        {
        case PurrSessionState.Connecting: return "Joining...";
        case PurrSessionState.Connected when session.server != 0 && session.open != 0:
            return runner.room.Length > 0 ? "Hosting. Others join with " + runner.room : "Opening the match...";
        case PurrSessionState.Connected when session.server != 0: return "Playing alone. Host, or Join a host.";
        case PurrSessionState.Connected: return "In the match at " + runner.room + ", " + session.pingMs + " ms.";
        default: return runner.message.Length > 0 ? runner.message : "Not in a match.";
        }
    }

    void OnGUI()
    {
        GUILayout.BeginArea(new Rect(12, 12, 300, 420), GUI.skin.box);
        GUILayout.Label(Status);
        GUILayout.BeginHorizontal();
        if (GUILayout.Button("Host")) Host();
        if (GUILayout.Button("Leave")) Leave();
        GUILayout.EndHorizontal();
        GUILayout.BeginHorizontal();
        address = GUILayout.TextField(address, GUILayout.Width(190));
        if (GUILayout.Button("Join")) Join();
        GUILayout.EndHorizontal();
        if (GUILayout.Button("Restart")) Restart();
        GUILayout.Space(8);
        GUILayout.Label(Scores.Length > 0 ? Scores : "No players yet.");
        GUILayout.Label("Move: WASD or arrows. Fire: Space.");
        GUILayout.EndArea();
    }
}
