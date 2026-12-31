// A built player of runner.mjs's: one opens a room, one joins by its code, and the match goes on when the first leaves.
using System;
using System.Collections;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using Session = PurrNet.Cheetah.Session;

public sealed class RunnerPlayer : MonoBehaviour
{
    static string Role => Environment.GetEnvironmentVariable("PURR_ROOMS_ROLE");
    static string Code => Path.Combine(Environment.GetEnvironmentVariable("PURR_ROOMS_FOLDER") ?? ".", "code.txt");

    // The lobby's View lambdas run on the GameObject that shows it
    public static void Show(PurrRunner runner)
    {
        var shape = new GameObject("Lobby");
        shape.SetActive(false);
        DontDestroyOnLoad(shape);
        shape.AddComponent<Lobby>();
        runner.views.Add(new PurrViewRule { match = "Lobby", prefab = shape });
    }

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    static void Boot()
    {
        if (Application.isEditor || Role == null) return;
        Show(FindAnyObjectByType<PurrRunner>());
        new GameObject("Player").AddComponent<RunnerPlayer>();
    }

    IEnumerator Start()
    {
        var ends = Time.realtimeSinceStartupAsDouble + 60;
        var steps = Role == "opens" ? Opens() : Joins();
        while (steps.MoveNext())
        {
            if (Time.realtimeSinceStartupAsDouble > ends)
            {
                var status = PurrRunner.current == null ? default : PurrRunner.current.status;
                Debug.LogError($"Runner rooms: {Role} timed out. consensus={status.consensus} region={LobbyView.region} ticks={LobbyView.ticks} players={LobbyView.players} message={PurrRunner.current?.message}");
                Application.Quit(1);
                yield break;
            }
            yield return null;
        }
        Debug.Log($"Runner rooms: {Role} done");
        Application.Quit(0);
    }

    static void Check(bool right, string what)
    {
        if (!right) throw new InvalidOperationException("Runner rooms: " + Role + ": " + what);
    }

    static bool In => PurrRunner.current != null && PurrRunner.current.status.consensus == 2 && PurrRunner.current.state == PurrSessionState.Connected;

    static IEnumerator Opens()
    {
        Session.Start();
        while (LobbyView.ticks < 30) yield return null;
        PurrNet.PlayerID came = default;
        var heard = 0;
        Session.PlayerJoined += player => { came = player; heard++; };
        var open = Session.OpenAsync();
        while (!open.IsCompleted) yield return null;
        Check(open.Result.ok && In && open.Result.room == PurrRunner.current.room, $"opening: {open.Result.reason} {open.Result.message}");
        while (LobbyView.region != "local" || PurrRunner.current.roomRegion != "local") yield return null;
        File.WriteAllText(Code + ".part", open.Result.room);
        File.Move(Code + ".part", Code);
        while (LobbyView.players != 2 || heard == 0) yield return null;
        Check(heard == 1 && Session.players.Count == 2 && Session.players[1] == came, $"{heard} joined, of {Session.players.Count}");
        Session.Leave();
        while (PurrRunner.current.status.consensus != 0) yield return null;
        var wait = Time.realtimeSinceStartupAsDouble + 1; // The goodbye goes out
        while (Time.realtimeSinceStartupAsDouble < wait) yield return null;
    }

    // The other player's room. Windows can hold the file for a moment after it got its name
    static bool Read(out string code)
    {
        code = null;
        if (!File.Exists(Code)) return false;
        try { code = File.ReadAllText(Code); }
        catch (IOException) { return false; }
        return true;
    }

    static IEnumerator Joins()
    {
        string code;
        while (PurrRunner.current == null || !Read(out code)) yield return null;
        PurrNet.PlayerID went = default;
        int left = 0, others = 0;
        Session.Connected += () => others = Session.players.Count;
        Session.PlayerLeft += player => { went = player; left++; };
        var join = Session.JoinAsync(code);
        while (!join.IsCompleted) yield return null;
        Check(join.Result.ok && In && join.Result.room == code, $"joining: {join.Result.reason} {join.Result.message}");
        Check(others == 2 && Session.players.Count == 2, $"{others} were there as it connected");
        var first = Session.players[0];
        while (LobbyView.players != 2) yield return null;
        while (LobbyView.players != 1 || left == 0 || LobbyView.region != "local" || PurrRunner.current.roomRegion != "local") yield return null; // Its region can come a moment later
        Check(left == 1 && went == first && Session.players.Count == 1, $"{left} left, {went}, not {first}");
        var from = LobbyView.ticks;
        while (LobbyView.ticks < from + 60) yield return null; // Nobody hosted it
    }
}
