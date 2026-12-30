// The Bells scene, played in Unity (Assets/Game/Bell.cs, Ringer.cs and BellHud.cs; the scene is Unity's own bytes, made
// by Assets/Editor/BellsSetup.cs): a C# event between simulated scripts.
// The Bell rings in each 30th tick, `Rang?.Invoke(rung)`. The Ringer subscribed its `Heard` in its
// [On] OnEarlySpawned, which makes the subscription the match's: each raise calls it inside the tick, and its fields are the
// match's, shown as any are. The BellHud, plain C#, subscribed its `Show` in its OnEnable: it hears the same raise, on
// this machine, as the raise's shown line plays.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using UnityEngine.UIElements;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class BellsTests
    {
        const string Scene = "Assets/Scenes/Bells.unity";

        PurrRunner runner;
        Bell bell;
        Ringer ringer;
        BellHud hud;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            bell = Object.FindAnyObjectByType<Bell>();
            ringer = Object.FindAnyObjectByType<Ringer>();
            hud = Object.FindAnyObjectByType<BellHud>();
            Assert.IsNotNull(bell, "the Bells scene has the Bell");
            Assert.IsNotNull(ringer, "...the Ringer");
            Assert.IsNotNull(hud, "...and the HUD");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(bell.gameObject) && bell.ticks > 0, 30, "the match to show the Bell and tick it");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
        }

        // Waits for `done`, by the clock
        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        [UnityTest]
        public IEnumerator ARaiseCallsTheSimulatedScriptsMethodInTheMatchAndAPlainScriptHearsItToo()
        {
            yield return Until(() => bell.rung >= 3, 30, "the Bell to ring three times");
            // The Ringer's method ran in the match, once a ring, handed the count the raise was: its fields are the
            // match's, shown in the same frame as the Bell's
            Assert.AreEqual(bell.rung, ringer.heard, "the Ringer's Heard ran once for each ring, in the match");
            Assert.AreEqual(bell.rung, ringer.last, "...handed the count the raise was");
            // The HUD heard each ring as its shown line played, handed the same count, once each
            yield return Until(() => hud.heard >= 3, 10, "the HUD to hear three rings");
            Assert.AreEqual(hud.heard, hud.last, "the HUD heard each ring once, in order, handed its count");
            // Plain C#'s delegate holds the HUD's method alone: the Ringer's subscription is the match's, so playing the
            // line didn't call Heard on this machine beside it (its count would be ahead of the Bell's)
            var rung = bell.rung;
            yield return Until(() => bell.rung > rung, 10, "another ring");
            Assert.AreEqual(bell.rung, ringer.heard, "the Ringer heard each ring once: in the match, not again as plain C#");
        }

        [UnityTest]
        public IEnumerator DevConsoleFitsTheViewportAndShowsPlainTextErrors()
        {
            const System.Reflection.BindingFlags Hidden = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic;
            typeof(PurrRunner).GetMethod("OpenConsole", Hidden).Invoke(runner, null);
            var panel = (VisualElement)typeof(PurrRunner).GetField("consoleBox", Hidden).GetValue(runner);
            var root = panel.parent;
            root.style.width = 1200;
            root.style.height = 720;
            var field = panel.Q<TextField>();
            var log = panel.Q<ScrollView>(className: "console-log");
            void Submit(string text)
            {
                field.value = text;
                typeof(PurrRunner).GetMethod("ConsoleSubmit", Hidden).Invoke(runner, null);
            }
            yield return null;
            yield return null;
            Assert.AreEqual(780, panel.layout.width);
            Assert.AreEqual(12, panel.layout.x);
            Assert.AreEqual(0, log.childCount);
            Assert.AreEqual(4, panel.Query(className: "console-keys").ToList().Count);
            // Unity 6.7 warns of every theme that styles its controls, so the console's rules are a sheet on its root
            StringAssert.DoesNotContain("CheetahConsole.uss", System.IO.File.ReadAllText("Packages/dev.purrnet.cheetah/Runtime/CheetahConsole.tss"));
#if UNITY_6000_0_OR_NEWER // (2022.3 has no placeholder)
            Assert.AreEqual("Enter a command", field.textEdition.placeholder);
#endif
            Assert.AreEqual(new Color32(130, 235, 205, 255), (Color32)panel.Q(className: "console-prompt").resolvedStyle.borderLeftColor);

            root.style.width = 360;
            root.style.height = 320;
            Submit("help");
            Submit("CheatRings <b>bad</b>");
            yield return null;
            yield return null;
            Assert.AreEqual(336, panel.layout.width);
            Assert.LessOrEqual(panel.layout.height, 296);
            Assert.LessOrEqual(panel.Q(className: "console-footer").worldBound.yMax, panel.worldBound.yMax);
            Assert.LessOrEqual(log.layout.height, 116);
            Assert.Greater(log.verticalScroller.highValue, 0);
            Assert.AreEqual(log.verticalScroller.highValue, log.verticalScroller.value, 1, "The latest reply should be visible");
            Assert.LessOrEqual(log.verticalScroller.layout.width, 12);
            var command = log[1].Q<Label>(className: "console-command");
            Assert.AreEqual("> CheatRings <b>bad</b>", command.text);
            Assert.IsFalse(command.enableRichText);
            Assert.AreEqual(new Color32(255, 184, 154, 255), (Color32)log[1].Q(className: "console-error").resolvedStyle.color);
            Assert.AreEqual("CheatRings <b>bad</b>", field.value);
            using (var clear = KeyDownEvent.GetPooled(Event.KeyboardEvent("^l"))) field.SendEvent(clear);
            Assert.AreEqual(0, log.childCount);
        }

        [UnityTest]
        public IEnumerator DevConsoleSendsOnlyDevCommands()
        {
            const System.Reflection.BindingFlags Hidden = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic;
            typeof(PurrRunner).GetMethod("OpenConsole", Hidden).Invoke(runner, null);
            yield return null;
            var field = (UnityEngine.UIElements.TextField)typeof(PurrRunner).GetField("consoleField", Hidden).GetValue(runner);
            void Submit(string text)
            {
                field.value = text;
                typeof(PurrRunner).GetMethod("ConsoleSubmit", Hidden).Invoke(runner, null);
            }
            var console = typeof(PurrRunner).GetMethod("ConsoleLine", Hidden);
            string Run(string line, uint mode) => (string)console.Invoke(runner, new object[] { line, mode });
            StringAssert.Contains("CheatRings", Run("CheatR", 1));
            StringAssert.Contains("[local]", Run("SetFov ", 1));
            Assert.AreEqual("SetFov ", Run("SetF", 2));
            StringAssert.StartsWith("!", Run("SetFov bad", 6));
            Assert.AreEqual(0, hud.fov);
            Assert.AreEqual("+Ran SetFov", Run("SetFov 30*2", 6));
            Assert.AreEqual(60, hud.fov);
            Assert.AreEqual("+hello there", Run("EchoHud \"hello there\" true", 6));
            Assert.AreEqual("+bell cheat: local " + bell.rung, Run("RingLabel", 6));
            hud.enabled = false;
            StringAssert.StartsWith("!No active", Run("SetFov 90", 6));
            hud.enabled = true;
            field.value = "CheatR 123";
            yield return null;
#if !UNITY_6000_0_OR_NEWER // 2022.3 keeps a caret within the text it last drew, and a batch run draws none
            var shown = UnityEngine.UIElements.UQueryExtensions.Q<UnityEngine.UIElements.TextElement>(field);
            var handle = typeof(UnityEngine.UIElements.TextElement).GetProperty("uitkTextHandle", Hidden).GetValue(shown);
            handle.GetType().GetMethod("Update", System.Type.EmptyTypes).Invoke(handle, null);
#endif
            field.SelectRange(6, 6);
            Assert.AreEqual(6, field.cursorIndex, "the caret is after the prefix");
            Assert.AreEqual(6, field.selectIndex, "there is no selection");
            using (var tab = UnityEngine.UIElements.KeyDownEvent.GetPooled(Event.KeyboardEvent("tab")))
                field.SendEvent(tab);
            Assert.AreEqual("CheatRings 123", field.value);
            Submit("CheatRings 1/0");
            Assert.AreEqual("CheatRings 1/0", field.value);
            string before = Run("", 9);
            try
            {
                Assert.AreEqual('=', Run("bind F6 SetFov 3*30", 6)[0]);
                Assert.AreEqual(60, hud.fov);
                Assert.AreEqual("Ran SetFov", Run("F6", 8));
                Assert.AreEqual(90, hud.fov);
                Submit("bind F6 CheatRings 50*100");
                Assert.IsEmpty(field.value);
                Run("", 10);
                typeof(PurrRunner).GetMethod("LoadShortcuts", Hidden).Invoke(runner, null);
                StringAssert.Contains("F6 CheatRings 50*100", Run("", 9));
                typeof(PurrRunner).GetMethod("CloseConsole", Hidden).Invoke(runner, null);
                typeof(PurrRunner).GetMethod("ConsoleShortcut", Hidden).Invoke(runner, new object[] { 5 });
            }
            finally
            {
                Run(before, 10);
                string key = (string)typeof(PurrRunner).GetProperty("BindingsKey", Hidden | System.Reflection.BindingFlags.Static).GetValue(null);
                if (before.Length == 0) PlayerPrefs.DeleteKey(key);
                else PlayerPrefs.SetString(key, before);
                PlayerPrefs.Save();
            }
            yield return Until(() => bell.rung >= 5000, 10, "the console command to change the match");
        }

        [UnityTest]
        public IEnumerator TheConsolesKeyIsTheProjectsAndTakesNoShortcut()
        {
            const System.Reflection.BindingFlags Hidden = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic;
            var console = typeof(PurrRunner).GetMethod("ConsoleLine", Hidden);
            string Run(string line, uint mode) => (string)console.Invoke(runner, new object[] { line, mode });
            var was = PurrRunner.FindConsoleKey;
            Assert.AreEqual(KeyCode.BackQuote, was(), "Project Settings' own, where nobody picked another");
            string before = Run("", 9);
            try
            {
                Assert.AreEqual('=', Run("bind F10 hash", 6)[0]);
                PurrRunner.FindConsoleKey = () => KeyCode.F10; // Picked during Play
                yield return null;
                yield return null;
                Assert.AreEqual("!F10 opens the console. Choose another key.", Run("bind F10 network", 6));
                StringAssert.Contains("F10 hash  (doesn't run", Run("binds", 0));
                LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex("console can't open with Mouse0"));
                PurrRunner.FindConsoleKey = () => KeyCode.Mouse0;
                yield return null;
                yield return null;
                PurrRunner.FindConsoleKey = () => KeyCode.None;
                yield return null;
                yield return null;
                Assert.AreEqual('=', Run("bind F10 network", 6)[0]);
            }
            finally
            {
                PurrRunner.FindConsoleKey = was;
                Run(before, 10);
            }
        }

        // What is [Dev] is in the editor's Play: a command of the game's, and a [View]
        [UnityTest]
        public IEnumerator ADevCommandAndViewAreInTheEditorsPlay()
        {
            bell.CheatRings(5000);
            yield return Until(() => bell.rung >= 5000, 10, "the [Dev] command to change the match");
            yield return Until(() => BellCheats.Drawn >= 5000, 10, "the [Dev] view to run");
            StringAssert.StartsWith("bell cheat: plain 5", BellCheats.Said);
        }
    }
}
#endif
