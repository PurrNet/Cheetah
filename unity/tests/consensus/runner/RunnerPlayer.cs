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
                Debug.LogError($"Runner rooms: {Role} timed out. consensus={status.consensus} ticks={LobbyView.ticks} players={LobbyView.players} message={PurrRunner.current?.message}");
                Application.Quit(1);
                yield break;
            }
            yield return null;
        }
        Debug.Log($"Runner rooms: {Role} done");
        Application.Quit(0);
    }

    static bool In => PurrRunner.current != null && PurrRunner.current.status.consensus == 2 && PurrRunner.current.state == PurrSessionState.Connected;

    static IEnumerator Opens()
    {
        while (LobbyView.ticks < 30) yield return null;
        Session.Open();
        while (!In || PurrRunner.current.room.Length == 0) yield return null;
        File.WriteAllText(Code + ".part", PurrRunner.current.room);
        File.Move(Code + ".part", Code);
        while (LobbyView.players != 2) yield return null;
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
        Session.Join(code);
        while (!In || LobbyView.players != 2) yield return null;
        while (LobbyView.players != 1) yield return null;
        var from = LobbyView.ticks;
        while (LobbyView.ticks < from + 60) yield return null; // Nobody hosted it
    }
}
