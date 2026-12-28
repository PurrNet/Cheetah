// One of the two games online.mjs starts, in the player it built: it presses the sample's own Host button and writes the
// room's code down, or types that code in the sample's field and presses Join. Then it moves, sees the other move, and
// the one that joined leaves. Nothing but the code goes from one to the other.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using File = System.IO.File;

public sealed class OnlinePlayer : MonoBehaviour
{
    static readonly string Role = Environment.GetEnvironmentVariable("ONLINE_ROLE");
    static readonly string Code = Environment.GetEnvironmentVariable("ONLINE_ROOM");
    static readonly List<string> said = new List<string>();
    static bool moves;

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    static void Boot()
    {
        if (Application.isEditor || string.IsNullOrEmpty(Role)) return;
        Application.logMessageReceived += (line, _, type) =>
        {
            if (type != LogType.Log) said.Add(type + ": " + line);
        };
        DontDestroyOnLoad(new GameObject("Online", typeof(OnlinePlayer)));
    }

    // The players' bodies in this machine's match, of whichever game was built
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
    static SimulatedIdentity[] Bodies => FindObjectsByType<SimulatedIdentity>().Where(b => b is Mover || b is Arena.Player).ToArray();
#else
    static SimulatedIdentity[] Bodies => FindObjectsByType<SimulatedIdentity>(FindObjectsSortMode.None).Where(b => b is Mover || b is Arena.Player).ToArray();
#endif
    static SimulatedIdentity Mine => Bodies.FirstOrDefault(b => b.isOwner);
    static SimulatedIdentity Theirs => Bodies.FirstOrDefault(b => !b.isOwner);

    static void Press(ref PurrEmbedInput input)
    {
        if (moves) input.Hold("rightArrow");
    }

    IEnumerator Start()
    {
        var steps = Role == "host" ? Hosts() : Role == "nowhere" ? Nowhere() : Joins();
        var ends = Time.realtimeSinceStartupAsDouble + 60;
        while (steps.MoveNext())
        {
            if (Time.realtimeSinceStartupAsDouble > ends)
            {
                Say("timed out");
                Application.Quit(1);
                yield break;
            }
            yield return null;
        }
        Say("done");
        Application.Quit(0);
    }

    static void Say(string what)
    {
        var runner = PurrRunner.current;
        Console.WriteLine($"[measured] {Role} {what}. room='{runner?.room}' message='{runner?.message}' state={runner?.state} hosts={runner?.status.server} open={runner?.status.open} consensus={runner?.status.consensus} players={Bodies.Length}");
        foreach (var line in said.Distinct()) Console.WriteLine($"[measured] {Role} Console {line}");
        said.Clear();
    }

    static IEnumerator Until(Func<bool> met)
    {
        while (!met()) yield return null;
    }

    static IEnumerator Seconds(float seconds)
    {
        var until = Time.realtimeSinceStartupAsDouble + seconds;
        return Until(() => Time.realtimeSinceStartupAsDouble >= until);
    }

    // The sample's menu, whichever it is
    static void PressHost()
    {
        var menu = FindAnyObjectByType<HostAndJoin.HostJoinMenu>();
        (menu != null ? menu.host : FindAnyObjectByType<Arena.Hud>().host).onClick.Invoke();
    }

    static void PressJoin(string code)
    {
        var menu = FindAnyObjectByType<HostAndJoin.HostJoinMenu>();
        var hud = FindAnyObjectByType<Arena.Hud>();
        (menu != null ? menu.address : hud.code).text = code;
        (menu != null ? menu.join : hud.join).onClick.Invoke();
    }

    // The menu is there, and no match till it starts one
    static IEnumerator Opened()
    {
        while (PurrRunner.current == null || FindAnyObjectByType<HostAndJoin.HostJoinMenu>() == null && FindAnyObjectByType<Arena.Hud>() == null) yield return null;
        for (var still = Seconds(0.5f); still.MoveNext();) yield return null;
        if (Bodies.Any(b => b.entity != default) || PurrRunner.current.state != PurrSessionState.Offline) throw new InvalidOperationException("a match runs before the menu starts one");
        PurrRunner.current.editInput += Press;
    }

    static IEnumerator Hosts()
    {
        for (var opened = Opened(); opened.MoveNext();) yield return null;
        PressHost();
        // A code, and no address
        for (var room = Until(() => PurrRunner.current.room.Length > 0 || PurrRunner.current.message.Length > 0); room.MoveNext();) yield return null;
        Say("pressed Host");
        for (var room = Until(() => PurrRunner.current.room.Length == 6); room.MoveNext();) yield return null;
        File.WriteAllText(Code + ".part", PurrRunner.current.room);
        File.Move(Code + ".part", Code);
        for (var both = Until(() => Bodies.Length == 2); both.MoveNext();) yield return null;
        var from = Theirs.transform.position.x;
        for (var seen = Until(() => Theirs != null && Theirs.transform.position.x > from + 1); seen.MoveNext();) yield return null;
        Say("saw the other player move");
        moves = true;
        // The other leaves: Arena takes its body away, and the first game leaves it standing where it was
        var (at, since) = (Theirs.transform.position, Time.realtimeSinceStartupAsDouble);
        for (var left = Until(() =>
        {
            if (Theirs == null) return true;
            if (Theirs.transform.position != at) (at, since) = (Theirs.transform.position, Time.realtimeSinceStartupAsDouble);
            return Time.realtimeSinceStartupAsDouble > since + 2;
        }); left.MoveNext();) yield return null;
    }

    static IEnumerator Nowhere()
    {
        for (var opened = Opened(); opened.MoveNext();) yield return null;
        PressHost();
        for (var told = Until(() => PurrRunner.current.message.Length > 0); told.MoveNext();) yield return null;
        for (var shown = Seconds(0.2f); shown.MoveNext();) yield return null;
        var menu = FindAnyObjectByType<HostAndJoin.HostJoinMenu>();
        Console.WriteLine("[measured] status line: " + (menu != null ? menu.status : FindAnyObjectByType<Arena.Hud>().status).text);
    }

    static IEnumerator Joins()
    {
        for (var opened = Opened(); opened.MoveNext();) yield return null;
        while (!File.Exists(Code)) yield return null;
        for (var held = Seconds(0.2f); held.MoveNext();) yield return null; // Windows can hold a file that just got its name
        PressJoin(File.ReadAllText(Code));
        for (var both = Until(() => Bodies.Length == 2 && Mine != null && PurrRunner.current.state == PurrSessionState.Connected); both.MoveNext();) yield return null;
        Say("pressed Join");
        moves = true;
        var from = Theirs.transform.position.x;
        for (var seen = Until(() => Theirs != null && Theirs.transform.position.x > from + 1); seen.MoveNext();) yield return null;
        Say("saw the other player move");
        Session.Leave(); // With the key held: the host waits for the body left behind to stand still
        for (var goodbye = Seconds(1); goodbye.MoveNext();) yield return null;
    }
}
