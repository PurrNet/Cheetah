using System;
using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using Unity.Profiling;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // Where the match's time goes, in a window (Tools > PurrNet Cheetah > Profiler):
    // each system of a tick and each view of a frame, by its name in C# and a link to its line, slowest first, over
    // the last second, the last five or since it was cleared; a tick's time over the last seconds as bars; and the
    // runner's own part of Unity's frame. The match times them only while Record is on (PurrRunner.Profiling), which
    // reads the clock around each system and view; off, nothing is timed. The rows and the sentences are the match's own,
    // made four times a second (purr/profile_window.h). They stay to be looked at while the game is paused, with Record
    // off and after Play, until another match runs.
    public sealed class PurrProfilerWindow : EditorWindow
    {
        const string MenuPath = "Tools/PurrNet Cheetah/Profiler";
        const string RecordKey = "PurrNet.Cheetah.ProfilerRecord";
        const float Pad = 6, Number = 76, Graph = 64;

        static readonly GUIContent[] SpanNames =
        {
            new GUIContent("Last second"), new GUIContent("Last 5 seconds"), new GUIContent("Since cleared"),
        };

        // How often the match is asked whether its numbers are others, and the seconds the bars are of: 16, by quarters
        const double AskEvery = 0.125;
        const int MostBars = 64;

        [SerializeField] int span;
        [SerializeField] bool record;
        Vector2 scroll;

        [NonSerialized] PurrProfilerKept kept = new PurrProfilerKept();
        [NonSerialized] PurrRunner of; // Whose it is
        [NonSerialized] double askedAt;
        // Where each system and view is written now, by its name in C#: a build that runs has the places it was built with
        [NonSerialized] readonly Dictionary<string, PurrPlace> places = new Dictionary<string, PurrPlace>();
        [NonSerialized] DateTime placesOf;
        // The runner's own markers in Unity's frame (PurrRunner.Frame, Show)
        [NonSerialized] ProfilerRecorder frameRecorder, showRecorder;
        [NonSerialized] GUIStyle right, link, header, summary;

        [MenuItem(MenuPath, false, 102)]
        public static void ShowWindow()
        {
            var window = GetWindow<PurrProfilerWindow>();
            window.Show();
        }

        void OnEnable()
        {
            titleContent = PurrWindowIcons.Title<PurrProfilerWindow>("Simulation Profiler", "Shows how long each system and view takes while Record is on");
            record = EditorPrefs.GetBool(RecordKey, true);
            kept = PurrProfilerKept.Saved();
            Apply();
            EditorApplication.update += Follow;
            EditorApplication.pauseStateChanged += Paused;
            EditorApplication.playModeStateChanged += Played;
            frameRecorder = ProfilerRecorder.StartNew(ProfilerCategory.Scripts, "PurrNet.Cheetah.Frame", 256);
            showRecorder = ProfilerRecorder.StartNew(ProfilerCategory.Scripts, "PurrNet.Cheetah.Show", 256);
        }

        void OnDisable()
        {
            EditorApplication.update -= Follow;
            EditorApplication.pauseStateChanged -= Paused;
            EditorApplication.playModeStateChanged -= Played;
            kept.Save();
            frameRecorder.Dispose();
            showRecorder.Dispose();
            // Nothing is timed with no window to show it: another one open says so again in its next Follow
            PurrRunner.Profiling = false;
        }

        void Apply()
        {
            PurrRunner.Profiling = record;
        }

        // Which numbers these are is said in the window (State)
        void Paused(PauseState _) => Repaint();
        void Played(PlayModeStateChange _) => Repaint();

        bool Running => EditorApplication.isPlaying && PurrRunner.current != null;

        // Between the editor's frames: what the match measured, where it's other than what is shown
        void Follow()
        {
            Apply();
            var runner = EditorApplication.isPlaying ? PurrRunner.current : null;
            if (runner == null) return;
            if (!ReferenceEquals(runner, of)) // The last match's numbers stay until another one's come
            {
                of = runner;
                kept.Drop();
                Repaint();
            }
            if (!record || EditorApplication.timeSinceStartup - askedAt < AskEvery) return;
            askedAt = EditorApplication.timeSinceStartup;
            if (kept.Take(runner.ReadProfile, Average(frameRecorder), Average(showRecorder))) Repaint();
        }

        void Clear()
        {
            kept.Drop();
            if (Running) PurrRunner.current.ClearProfile();
        }

        void Styles()
        {
            if (right != null) return;
            right = new GUIStyle(EditorStyles.label) { alignment = TextAnchor.MiddleRight, padding = new RectOffset(0, 4, 0, 0) };
            link = new GUIStyle(EditorStyles.label) { clipping = TextClipping.Clip };
            link.normal.textColor = link.hover.textColor = EditorStyles.linkLabel.normal.textColor;
            summary = new GUIStyle(EditorStyles.boldLabel) { wordWrap = true };
            header = new GUIStyle(EditorStyles.miniBoldLabel) { alignment = TextAnchor.MiddleRight, padding = new RectOffset(0, 4, 0, 0) };
        }

        void OnGUI()
        {
            Styles();
            using (new EditorGUILayout.HorizontalScope(EditorStyles.toolbar))
            {
                var recording = GUILayout.Toggle(record, new GUIContent("Record", "Time each system and view of the match. Turn it off to hold the numbers still while the game goes on"), EditorStyles.toolbarButton, GUILayout.ExpandWidth(false));
                if (recording != record)
                {
                    record = recording;
                    EditorPrefs.SetBool(RecordKey, record);
                    Apply();
                }
                if (GUILayout.Button(new GUIContent("Clear", "Restart \"Since cleared\""), EditorStyles.toolbarButton, GUILayout.ExpandWidth(false))) Clear();
                GUILayout.Space(8);
                span = EditorGUILayout.Popup(span, SpanNames, EditorStyles.toolbarPopup, GUILayout.Width(110));
                GUILayout.FlexibleSpace();
                var shown = kept.Of(span);
                if (shown != null && State(shown) is { } state) GUILayout.Label(state, EditorStyles.miniLabel);
            }
            var read = kept.Of(span);
            if (read == null)
            {
                Say(!EditorApplication.isPlaying ? "Enter Play with Record on to time the match's systems and views."
                    : PurrRunner.current == null ? "No match is running. Open a scene with a PurrRunner."
                    : !record ? "Turn on Record to see where the match's time goes."
                    : "Measuring...");
                return;
            }
            Name();
            scroll = EditorGUILayout.BeginScrollView(scroll);
            GUILayout.Space(Pad);
            GUILayout.Label(read.summary, summary);
            if (read.cost.Length > 0)
                GUILayout.Label(new GUIContent(read.cost,
                    "This machine guesses the other players' inputs. Where a guess was wrong, it goes back to that tick and runs it and the ones after it again. The time includes restoring the world"), EditorStyles.wordWrappedLabel);
            if (kept.matchMs > 0 || kept.showMs > 0)
                GUILayout.Label($"In Unity's frame: the match {kept.matchMs:0.00} ms, updating Unity's objects {kept.showMs:0.00} ms", EditorStyles.wordWrappedLabel);
            GUILayout.Space(Pad);
            Bars(read);
            GUILayout.Space(Pad);
            Table("Systems", "a tick", read.systems, read.ticks == 0 ? "No tick ran." : null);
            GUILayout.Space(Pad * 2);
            Table("Views", "a frame", read.views, read.views.Count == 0 ? "The game has no views." : null);
            GUILayout.Space(Pad);
            EditorGUILayout.LabelField("Systems that run at the same time on several threads can add up to more than the tick took.", EditorStyles.wordWrappedMiniLabel);
            EditorGUILayout.EndScrollView();
        }

        void Say(string text)
        {
            GUILayout.Space(Pad);
            EditorGUILayout.LabelField(text, EditorStyles.wordWrappedLabel);
        }

        // Which numbers these are, where they aren't the match's as it runs: null where they are
        GUIContent State(PurrProfileShown read)
        {
            if (!Running) return new GUIContent("Last Play", "The match that ran last. These stay until another one runs");
            if (!record) return new GUIContent("Record is off", "The match goes on, and these are from before Record was turned off");
            return EditorApplication.isPaused || read.paused ? new GUIContent("Paused", "These are from before the pause") : null;
        }

        // A tick's time in each quarter second kept, as bars: the last 16 seconds, the newest at the right
        void Bars(PurrProfileShown read)
        {
            var rect = GUILayoutUtility.GetRect(0, Graph, GUILayout.ExpandWidth(true));
            rect.xMin += Pad;
            rect.xMax -= Pad;
            EditorGUI.DrawRect(rect, new Color(0, 0, 0, EditorGUIUtility.isProSkin ? 0.25f : 0.08f));
            var each = read.bars;
            var most = 1e-6;
            foreach (var ms in each) most = Math.Max(most, ms);
            var width = rect.width / MostBars;
            var bar = EditorGUIUtility.isProSkin ? new Color(0.35f, 0.65f, 1f) : new Color(0.15f, 0.45f, 0.85f);
            for (var i = 0; i < each.Length; i++)
            {
                var height = (float)(each[i] / most) * (rect.height - 2);
                var x = rect.xMax - (each.Length - i) * width;
                if (x < rect.xMin) continue;
                EditorGUI.DrawRect(new Rect(x + 1, rect.yMax - height, Math.Max(1, width - 2), height), bar);
            }
            GUI.Label(new Rect(rect.x + 4, rect.y + 2, 260, 16), read.highest, EditorStyles.miniLabel);
        }

        // The places the schedule beside the last build has, read again where that is another's
        void Name()
        {
            var written = File.GetLastWriteTimeUtc(PurrScheduleFile.Written);
            if (written == placesOf) return;
            var made = PurrScheduleFile.Read();
            if (made == null) return; // Being written: the next look has it
            placesOf = written;
            places.Clear();
            foreach (var system in made.systems)
            {
                if (!string.IsNullOrEmpty(system.file)) places[system.name] = new PurrPlace { file = system.file, line = system.line, column = system.column };
            }
        }

        // Where a row's code is: as the schedule has it now, or as the build that runs was made with
        PurrPlace Place(PurrProfileRow row)
        {
            return places.TryGetValue(row.name, out var now) ? now
                : row.file.Length == 0 ? default : new PurrPlace { file = PurrSchedule.InProject(row.file), line = row.line, column = row.column };
        }

        void Table(string title, string per, List<PurrProfileRow> rows, string none)
        {
            using (new EditorGUILayout.HorizontalScope())
            {
                GUILayout.Label(title, EditorStyles.boldLabel, GUILayout.ExpandWidth(true));
                GUILayout.Label(new GUIContent("ms " + per, $"Average time in {per}"), header, GUILayout.Width(Number));
                GUILayout.Label(new GUIContent("%", $"Share of all {title.ToLowerInvariant()}' time"), header, GUILayout.Width(Number));
                GUILayout.Label(new GUIContent("ms a run", "Average time of one run"), header, GUILayout.Width(Number));
                GUILayout.Label(new GUIContent("last ms", "Time of the last run"), header, GUILayout.Width(Number));
                GUILayout.Label(new GUIContent("runs " + per, $"Average runs in {per}"), header, GUILayout.Width(Number));
            }
            if (none != null)
            {
                EditorGUILayout.LabelField(none, EditorStyles.miniLabel);
                return;
            }
            var fill = EditorGUIUtility.isProSkin ? new Color(0.35f, 0.65f, 1f, 0.25f) : new Color(0.15f, 0.45f, 0.85f, 0.18f);
            foreach (var row in rows)
            {
                var rect = EditorGUILayout.GetControlRect();
                var nameRect = new Rect(rect.x, rect.y, rect.width - Number * 5, rect.height);
                EditorGUI.DrawRect(new Rect(rect.x, rect.y + 1, (float)(rect.width * row.share), rect.height - 2), fill);
                var place = Place(row);
                if (place.Known)
                {
                    if (GUI.Button(nameRect, new GUIContent(row.name, place.ToString()), link)) PurrSchedule.Open(place);
                    EditorGUIUtility.AddCursorRect(nameRect, MouseCursor.Link);
                }
                else GUI.Label(nameRect, row.name);
                for (var i = 0; i < row.columns.Length; i++) GUI.Label(new Rect(rect.xMax - Number * (5 - i), rect.y, Number, rect.height), row.columns[i], right);
            }
        }

        // A marker's time a frame over the frames the recorder holds, in milliseconds
        static double Average(ProfilerRecorder recorder)
        {
            if (!recorder.Valid || recorder.Count == 0) return 0;
            double sum = 0;
            for (var i = 0; i < recorder.Count; i++) sum += recorder.GetSample(i).Value;
            return sum / recorder.Count * 1e-6;
        }
    }

    // What the window shows of a match, each span as the match gave it last, and the runner's part of Unity's frame then.
    // Scripts reload after an edit, and the numbers that said what to edit are still wanted: it is kept for this session
    // of the editor, not in the window's layout, which is a file of the project's
    [Serializable]
    internal sealed class PurrProfilerKept
    {
        internal static readonly float[] Spans = { 1, 5, 0 }; // Seconds, by the window's choices; 0: since cleared

        public byte[] second, five, cleared;
        public double matchMs, showMs;

        [NonSerialized] PurrProfileShown[] read;

        // The span `which` of Spans, or null where nothing was measured
        internal PurrProfileShown Of(int which)
        {
            read ??= new[] { PurrProfileShown.Read(second), PurrProfileShown.Read(five), PurrProfileShown.Read(cleared) };
            return read[which];
        }

        // The spans as the match has them now, where they are others than those kept
        internal bool Take(Func<float, byte[]> of, double match, double show)
        {
            var newest = of(Spans[0]);
            if (newest == null || PurrProfileShown.Read(newest)?.number == Of(0)?.number) return false;
            (second, five, cleared) = (newest, of(Spans[1]), of(Spans[2]));
            (matchMs, showMs) = (match, show);
            read = null;
            return true;
        }

        internal void Drop()
        {
            second = five = cleared = null;
            matchMs = showMs = 0;
            read = null;
        }

        const string Key = "PurrNet.Cheetah.ProfilerKept";

        internal void Save()
        {
            if (Of(0) != null) SessionState.SetString(Key, JsonUtility.ToJson(this));
            else SessionState.EraseString(Key);
        }

        internal static PurrProfilerKept Saved()
        {
            var text = SessionState.GetString(Key, "");
            return (string.IsNullOrEmpty(text) ? null : JsonUtility.FromJson<PurrProfilerKept>(text)) ?? new PurrProfilerKept();
        }
    }
}
