// A match of this game played tick by tick with the same commands at the same ticks, and written down: each tick's
// world hash, and where Unity has each entity's GameObject and what plain C# reads of its simulated classes then.
// The editor's Play and a built player each write one, and the two are compared line by line (unity/tests/players.mjs):
// a player plays the editor's match where every line is the same.
//
// Plain C#, as a game's own view code is: it reads simulated classes' fields and calls their commands as any script
// does, through what the package wove into this assembly. So what a player's build strips or can't compile ahead of
// time of that (IL2CPP, managed stripping at its highest) fails here, in words or in a line that differs.
//
// The match is paused as soon as it runs and stepped one tick a frame (PurrRunner's time travel), so a command lands
// on the same tick wherever frames fall: a batch player runs thousands of frames a second, and the editor's Play
// under a test runner does as it pleases.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using PurrNet.Cheetah.Unity;
using UnityEngine;
// An Entity's GetComponent and HasComponent, without the rest of the API's names
using static PurrNet.Cheetah.Identities;

namespace Identities
{
    public sealed class MatchRecord : MonoBehaviour
    {
        public const uint FirstCommand = 60; // The match is paused before it, wherever it's played
        public const uint LastTick = 200;
        public const uint Seed = 20261204;
        static readonly string Arguments = "--start --seed " + Seed;
        const float LimitSeconds = 120;
        const float StartSeconds = 10;

        public string path;
        public bool quitWhenDone;

        public bool Done { get; private set; }
        public string Failed { get; private set; }
        public uint PausedAt { get; private set; }

        readonly StringBuilder text = new StringBuilder();
        readonly List<PurrEntity> views = new List<PurrEntity>();
        PurrRunner runner;
        bool seeded, keeping, paused, stepDue;
        uint written;
        float started;
        const int Asked = 7; // What this script writes in the Scout's [Local] field, for the simulation's view to answer
        float askedAt = -1;
        // The Target, whose Health has shown lines (Assets/Game/Shown/Health.cs), and what its C# event told this script
        // since the match was paused
        global::Shown.Health target;
        int told, toldHealth;

#if UNITY_WEBGL && !UNITY_EDITOR
        // A page has no file to write and no process to end: the record and how it ended go to the page's server
        [System.Runtime.InteropServices.DllImport("__Internal")] static extern void MatchRecordPost(string record, string result);
        [System.Runtime.InteropServices.DllImport("__Internal")] static extern void MatchRecordSay(string line);
        bool posted;

        // A page's game takes its arguments once, as it first starts, so one started again with
        // the seed would keep its own: the runner is made here with it, as the scene is in and before the package
        // looks for one
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.BeforeSceneLoad)]
        static void SeededOnAPage()
        {
            if (Application.absoluteURL.IndexOf("purr-record", StringComparison.Ordinal) < 0) return;
            UnityEngine.SceneManagement.SceneManager.sceneLoaded += Made;
        }

        static void Made(UnityEngine.SceneManagement.Scene scene, UnityEngine.SceneManagement.LoadSceneMode mode)
        {
            UnityEngine.SceneManagement.SceneManager.sceneLoaded -= Made;
            var made = new GameObject("Purr");
            made.SetActive(false);
            made.AddComponent<PurrRunner>().arguments = Arguments;
            made.SetActive(true);
        }
#endif

        // A player started with -purr-record <file> plays the match and writes it there, then quits: 0 where it did.
        // A WebGL player's page asked for with ?purr-record plays it and posts it to the server the page came from.
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        static void FromCommandLine()
        {
            if (Application.isEditor) return;
#if UNITY_WEBGL
            if (Application.absoluteURL.IndexOf("purr-record", StringComparison.Ordinal) < 0) return;
            var to = "";
#else
            var args = Environment.GetCommandLineArgs();
            var at = Array.IndexOf(args, "-purr-record");
            if (at < 0 || at + 1 >= args.Length) return;
            var to = args[at + 1];
#endif
            var made = new GameObject("Match record");
            DontDestroyOnLoad(made);
            var record = made.AddComponent<MatchRecord>();
            record.path = to;
            record.quitWhenDone = true;
        }

        void Start()
        {
            started = Time.realtimeSinceStartup;
            text.Append("purr match record 1\n");
        }

        void Update()
        {
            if (Done) return;
            if (Time.realtimeSinceStartup - started > LimitSeconds)
            {
                Fail($"the match didn't reach tick {LastTick} in {LimitSeconds} seconds: it was at {written}" + (runner == null ? ", with no PurrRunner" : !runner.running ? ", with a runner that isn't running" : $", {runner.travel.state}, {Text(runner.travel)}"));
                return;
            }
            if (runner == null) runner = FindAnyObjectByType<PurrRunner>();
            if (runner != null && !seeded)
            {
                // A match's seed is its own unless it's told one, and the entities it makes are named from it: the
                // runner the scene was given is started again with this match's, as a game's own menu would
                seeded = true;
                // ...and nobody is at its devices: the player's input is the match's, hashed with it, and says where
                // the mouse is from the top of the screen and whether there's a touchscreen, which a page's canvas and
                // the editor's window answer each their own way
                runner.editInput += (ref PurrEmbedInput input) => input = default;
                if (runner.arguments == Arguments) return; // A page's, which had it from the start (SeededOnAPage)
                runner.enabled = false;
                runner.arguments = Arguments;
                runner.enabled = true;
                return;
            }
            if (runner == null || !runner.running)
            {
                // A game that can't start says why once, as it's asked to (the log has it): nothing to wait for
                if (Time.realtimeSinceStartup - started > StartSeconds) Fail(runner == null ? $"no PurrRunner was made in {StartSeconds} seconds" : $"the PurrRunner isn't running after {StartSeconds} seconds: the log says why");
                return;
            }
            if (!keeping)
            {
                // A player keeps no ticks unless its game asks: this one's test does, to pause and step
                runner.timeTravel = PurrTimeTravel.EditorAndPlayers;
                runner.KeepTicks();
                keeping = true;
            }
            if (!paused)
            {
                // Once the match runs its ticks: one paused before its first tick, and stepped in the frame it was
                // paused in, keeps the step and makes no tick of it
                var live = runner.travel;
                if (live.state != PurrTravelState.Live || live.last < 2) return;
                if (!Answered()) return;
                // The Target's first frame showed what the match has (its bar was the Image's own 1 until then): what
                // its lines show from here on is the ticks', the same wherever frames fall
                if (!TargetShown()) return;
                if (!runner.Pause()) return; // Not yet a match to pause
                paused = true;
                PausedAt = runner.travel.shown;
                if (PausedAt >= FirstCommand)
                {
                    Fail($"the match was at tick {PausedAt} before it could be paused, past the first command's tick {FirstCommand}");
                    return;
                }
                // Where it paused is each run's own, and its frame may not show that tick's objects yet: the ticks
                // stepped to from there are what's written, and compared
                text.Append("paused\n");
                written = PausedAt;
                stepDue = true;
                return;
            }
            var travel = runner.travel;
            if (travel.state != PurrTravelState.Paused)
            {
                Fail($"the match isn't paused any more: {travel.state}, {Text(travel)}");
                return;
            }
            if (stepDue)
            {
                stepDue = false;
                if (!runner.Step()) Fail($"the match can't step past tick {written}: {Text(runner.travel)}");
                return;
            }
            if (travel.shown == written) return; // The step asked for comes at the next frame
            written = travel.shown;
            Write(travel);
            if (written >= LastTick)
            {
                Finish();
                return;
            }
            Command(written);
            if (!runner.Step()) Fail($"the match can't step past tick {written}: {Text(runner.travel)}");
        }

        // This script writes a [Local] field of the Scout, once, and the simulation's view answers it in another,
        // which plain C# reads back: before the match is paused, because both are this machine's alone and no
        // tick's, so every tick written has the answer whatever frame it was written in
        bool Answered()
        {
            var scout = Scout();
            if (askedAt < 0)
            {
                askedAt = Time.realtimeSinceStartup;
                scout.asked = Asked;
            }
            if (scout.answered == Asked * 2 + 1) return true;
            if (Time.realtimeSinceStartup - askedAt > StartSeconds)
                Fail($"the Scout's view didn't answer what plain C# wrote in its [Local] field in {StartSeconds} seconds: asked {scout.asked}, answered {scout.answered}");
            return false;
        }

        static string Text(PurrTravel travel)
        {
            var why = travel.why;
            return $"shown {travel.shown}, last {travel.last}" + (why.Length > 0 ? ", " + why : "");
        }

        // What this machine's player does, by the tick it's done at
        void Command(uint tick)
        {
            switch (tick)
            {
                case FirstCommand: Launcher().Fire(new Vector3(0, 0, 1)); break;
                case 75: Patient().Poison(); break;
                case 90: Scout().Count(5, 3); break;
                case 100: Launcher().Fire(new Vector3(1, 0, 1)); break;
                case 104: Launcher().Fire(new Vector3(-1, 0, 0.5f)); break;
                case 130: Patient().Cure(); break;
                case 140: Scout().Forget(); break;
                case 150: Scout().Count(40, 2); break;
                case 160: Patient().Poison(); break;
                // The Target is hit twice and then killed: lines shown once, lines kept true, and a line of the tick
                // that destroys its entity
                case 80: target.Strike(25); break;
                case 120: target.Strike(15); break;
                case 170: target.Strike(1000); break;
            }
        }

        // Whether the Target has been shown for the first time: its bar says the health the scene gave it. From
        // then on this script hears its C# event, as a HUD would.
        bool TargetShown()
        {
            if (target == null)
            {
                var found = GameObject.Find("Target");
                if (found == null || !found.TryGetComponent(out target)) return false;
            }
            if (target.healthBar.fillAmount != 0.8f) return false;
            target.OnHealthChanged += (now, most) =>
            {
                told++;
                toldHealth = now;
            };
            return true;
        }

        static Launcher Launcher() => GameObject.Find("Launcher").GetComponent<Launcher>();
        static Health Patient() => GameObject.Find("Patient").GetComponent<Health>();
        static Scout Scout() => GameObject.Find("Scout").GetComponent<Scout>();

        void Write(PurrTravel travel)
        {
            text.Append("tick ").Append(travel.shown).Append(' ').Append(travel.hash.ToString("x16", CultureInfo.InvariantCulture)).Append('\n');
            views.Clear();
            foreach (var view in SceneObjects.All<PurrEntity>(inactive: true))
            {
                if (view.showing) views.Add(view);
            }
            views.Sort((a, b) =>
            {
                PurrEntityId x = a.entity, y = b.entity;
                return x.birth != y.birth ? x.birth.CompareTo(y.birth) : x.lineage.CompareTo(y.lineage);
            });
            foreach (var view in views)
            {
                var item = view.gameObject;
                var at = item.transform;
                PurrEntityId id = view.entity;
                text.Append("  ").Append(id.birth.ToString("x", CultureInfo.InvariantCulture)).Append(':').Append(id.lineage.ToString("x", CultureInfo.InvariantCulture));
                text.Append(' ').Append(item.name).Append(item.activeInHierarchy ? " on" : " off");
                text.Append(" under ").Append(at.parent != null ? at.parent.name : "-");
                text.Append(" at ");
                Put(at.localPosition);
                text.Append(" turned ");
                var turn = at.localRotation;
                Put(turn.x).Put(turn.y).Put(turn.z).Put(turn.w);
                text.Append(" scaled ");
                Put(at.localScale);
                // What plain C# reads of the object's simulated classes: their fields as the tick shown has them,
                // and the classes an entity gains and loses
                if (item.TryGetComponent<Health>(out var health))
                {
                    text.Append(" health ").Append(health.value);
                    text.Append(item.TryGetComponent<Poisoned>(out var poisoned) && poisoned.enabled ? " poisoned" : " well");
                }
                if (item.TryGetComponent<Launcher>(out var launcher))
                {
                    // Not its `fired`: the project's tests keep that one a field no plain code reads
                    // (MatchTests.Woven.cs), and what it counts is seen here as the balls that fly
                    text.Append(" speed ");
                    Put(launcher.speed);
                }
                if (item.TryGetComponent<Mover>(out var mover))
                {
                    text.Append(" velocity ");
                    Put(mover.velocity);
                    text.Append(" travelled ");
                    Put(mover.travelled);
                }
                if (item.TryGetComponent<Spinner>(out var spinner))
                {
                    text.Append(" turn ");
                    Put(spinner.turn);
                }
                if (item.TryGetComponent<Ball>(out var ball))
                {
                    text.Append(" age ");
                    Put(ball.age);
                    text.Append(" home ");
                    Put(ball.home);
                    text.Append(" launcher ").Append(ball.launcher.birth.ToString("x", CultureInfo.InvariantCulture)).Append(':').Append(ball.launcher.lineage.ToString("x", CultureInfo.InvariantCulture));
                }
                if (item.TryGetComponent<Scout>(out var scout))
                {
                    // What plain C# reads beyond numbers: a reference by its
                    // class, one that names nothing, a struct of the game's own, lists, what an Entity answers, and
                    // the view's answer to what this script wrote
                    text.Append(" watched ").Append(scout.watched != null ? scout.watched.name : "-");
                    text.Append(" nobody ").Append(ReferenceEquals(scout.nobody, null) ? "-" : "someone");
                    var last = scout.last;
                    text.Append(" last ");
                    Put(last.at);
                    text.Append(last.shots).Append(last.alarm == Alarm.Raised ? " raised " : " quiet ").Append(last.of != null ? last.of.name : "-");
                    text.Append(" counts ").Append(scout.counts.Count);
                    for (var i = 0; i < scout.counts.Count; i++) text.Append(',').Append(scout.counts[i]);
                    text.Append(" known ").Append(scout.known.Count);
                    for (var i = 0; i < scout.known.Count; i++) text.Append(',').Append(scout.known[i] != null ? scout.known[i].name : "-");
                    var entity = scout.entity;
                    text.Append(" badge ").Append(entity.HasComponent<Badge>() ? entity.GetComponent<Badge>().rank : -1);
                    text.Append(" asks ").Append(last.of != null && ReferenceEquals(last.of.entity.GetComponent<Launcher>(), last.of) ? "launcher" : "-");
                    text.Append(entity.HasComponent<Launcher>() ? " both" : " one");
                    text.Append(" answered ").Append(scout.answered);
                }
                text.Append('\n');
            }
            text.Append("  seen ").Append(Seen.poisonedOn).Append(' ').Append(Seen.poisonedOff).Append(' ').Append(Seen.healthAsPoisoned).Append('\n');
            // What the Target's shown lines did by this tick: what its event told, where its bar is, whether this
            // tick set its Animator's trigger (taken back here, so each tick says its own), and the effects its
            // death's shown line made, with where the last one is: the place the simulation had the entity at
            var alive = target.gameObject.activeInHierarchy;
            text.Append("  shown told ").Append(told).Append(' ').Append(toldHealth).Append(" bar ");
            Put(target.healthBar.fillAmount);
            var hit = alive && target.animator.GetBool("Hit");
            if (hit) target.animator.ResetTrigger("Hit");
            var made = global::Shown.Effects.Made();
            text.Append(hit ? "hit" : "still").Append(" effects ").Append(made.Count);
            if (made.Count > 0)
            {
                text.Append(" at ");
                Put(made[made.Count - 1].transform.position);
            }
            text.Append('\n');
        }

        // A float by its bits: the same match has the same ones
        MatchRecord Put(float value)
        {
            text.Append(BitConverter.SingleToInt32Bits(value).ToString("x8", CultureInfo.InvariantCulture)).Append(' ');
            return this;
        }

        void Put(Vector3 value) => Put(value.x).Put(value.y).Put(value.z);

        void Finish()
        {
            text.Append("done\n");
            Save();
            Done = true;
            if (quitWhenDone) Application.Quit(0);
        }

        void Fail(string why)
        {
            Failed = why;
            text.Append("failed: ").Append(why).Append('\n');
            Debug.LogError("Match record: " + why);
            Save();
            Done = true;
            if (quitWhenDone) Application.Quit(3);
        }

        void Save()
        {
#if UNITY_WEBGL && !UNITY_EDITOR
            if (quitWhenDone && !posted)
            {
                posted = true;
                if (Failed != null) MatchRecordSay("Match record: " + Failed);
                MatchRecordPost(text.ToString(), Failed == null ? "0" : "3");
            }
#endif
            if (string.IsNullOrEmpty(path)) return;
            var folder = Path.GetDirectoryName(Path.GetFullPath(path));
            if (!string.IsNullOrEmpty(folder)) Directory.CreateDirectory(folder);
            File.WriteAllText(path, text.ToString());
        }
    }
}
