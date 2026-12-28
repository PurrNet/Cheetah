// One of the players ranked.mjs starts: it begins in the menu, joins the match with its pass the way it's told, says
// which level that is in, sees the other player move and leaves.
using System;
using System.Collections;
using System.Linq;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;

public sealed class RankedPlayer : MonoBehaviour
{
    static readonly string Pass = Environment.GetEnvironmentVariable("RANKED_PASS");
    static readonly string Way = Environment.GetEnvironmentVariable("RANKED_WAY");
    static readonly string Level = Environment.GetEnvironmentVariable("RANKED_LEVEL");

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    static void Boot()
    {
        if (Application.isEditor || string.IsNullOrEmpty(Pass)) return;
        Application.logMessageReceived += (line, _, type) =>
        {
            if (type != LogType.Log) Say($"{type}: {line}");
        };
        DontDestroyOnLoad(new GameObject("Ranked", typeof(RankedPlayer)));
    }

    static void Say(string what) => Console.WriteLine("[ranked] " + what);
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
    static Mover[] Bodies => FindObjectsByType<Mover>();
#else
    static Mover[] Bodies => FindObjectsByType<Mover>(FindObjectsSortMode.None);
#endif
    static string Scenes => string.Join("+", Enumerable.Range(0, SceneManager.sceneCount).Select(i => SceneManager.GetSceneAt(i).name));
    static bool InMatch => PurrRunner.current != null && PurrRunner.current.status.consensus == 2
                           && PurrRunner.current.state == PurrSessionState.Connected && Bodies.Any(b => b.isOwner);

    static void Press(ref PurrEmbedInput input) => input.Hold("rightArrow");

    IEnumerator Start()
    {
        var steps = Steps();
        var ends = Time.realtimeSinceStartupAsDouble + 100;
        while (steps.MoveNext())
        {
            if (Time.realtimeSinceStartupAsDouble > ends)
            {
                var runner = PurrRunner.current;
                Say($"timed out in {Scenes}: state={runner?.state} consensus={runner?.status.consensus} room='{runner?.room}' message='{runner?.message}' players={Bodies.Length}");
                Application.Quit(1);
                yield break;
            }
            yield return null;
        }
        Application.Quit(0);
    }

    static IEnumerator Alone()
    {
        SceneManager.LoadScene(Level);
        while (Scenes != Level) yield return null;
        Session.Start();
        while (PurrRunner.current == null || !PurrRunner.current.running || !Bodies.Any(b => b.isOwner)) yield return null;
        Say($"alone in {Scenes}");
    }

    static IEnumerator Steps()
    {
        if (Way != "menu") for (var alone = Alone(); alone.MoveNext();) yield return null;
        if (Way == "back")
        {
            Session.Leave();
            SceneManager.LoadScene("Menu");
            while (Scenes != "Menu") yield return null;
            for (var i = 0; i < 10; i++) yield return null;
            Say("back in the menu");
        }
        Session.Join(Pass);
        if (Way != "level") SceneManager.LoadScene(Level);
        // The match's level is loaded beside the one this player was in, which is unloaded then: both are there for a moment
        while (!InMatch || SceneManager.sceneCount > 1) yield return null;
        Say($"in {Scenes} as player {PurrRunner.current.status.player} of {PurrRunner.current.room}");
        PurrRunner.current.editInput += Press;
        while (Bodies.Length < 2) yield return null;
        var from = Bodies.First(b => !b.isOwner).transform.position.x;
        while (!Bodies.Any(b => !b.isOwner && b.transform.position.x > from + 1)) yield return null;
        Say($"both in {Scenes}");
        for (var end = Time.realtimeSinceStartupAsDouble + 2; Time.realtimeSinceStartupAsDouble < end;) yield return null;
        Session.Leave();
        for (var end = Time.realtimeSinceStartupAsDouble + 0.5; Time.realtimeSinceStartupAsDouble < end;) yield return null;
    }
}
