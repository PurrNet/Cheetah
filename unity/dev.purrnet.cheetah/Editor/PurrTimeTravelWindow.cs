using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // Time travel in a window (Tools > PurrNet Cheetah > Time Travel): pause the match, step it a tick at a time, drag
    // through the ticks kept, go on from one, and save or open a recording. What it calls is the runner's (PurrRunner.Pause
    // and the rest). With players of other machines in the match nothing stops for them: the
    // match goes on behind what this editor shows. Unity's own Pause is apart: it stops the editor's frames, where this
    // one keeps them, so views go on showing the tick paused at.
    public sealed class PurrTimeTravelWindow : EditorWindow
    {
        const string MenuPath = "Tools/PurrNet Cheetah/Time Travel";
        const double Every = 0.1;

        double drawnAt;
        bool dragging;

        [MenuItem(MenuPath, false, 101)]
        public static void ShowWindow()
        {
            var window = GetWindow<PurrTimeTravelWindow>();
            window.Show();
        }

        void OnEnable()
        {
            titleContent = PurrWindowIcons.Title<PurrTimeTravelWindow>("Time Travel", "Pause, step, rewind and record the match");
            EditorApplication.update += Follow;
        }

        void OnDisable()
        {
            EditorApplication.update -= Follow;
        }

        void Follow()
        {
            if (!Application.isPlaying || EditorApplication.timeSinceStartup - drawnAt < Every) return;
            drawnAt = EditorApplication.timeSinceStartup;
            Repaint();
        }

        void OnGUI()
        {
            var runner = PurrRunner.current;
            if (!Application.isPlaying || runner == null || !runner.running)
            {
                EditorGUILayout.HelpBox("Enter Play to use time travel. Set the runner's Time Travel and Keep Seconds to choose what it keeps.", MessageType.None);
                return;
            }
            var t = runner.travel;
            if (t.state == PurrTravelState.Off)
            {
                EditorGUILayout.HelpBox("Set the runner's Time Travel to Editor to keep ticks.", MessageType.None);
                if (GUILayout.Button("Keep ticks", GUILayout.Width(120)))
                {
                    runner.timeTravel = PurrTimeTravel.Editor;
                    runner.KeepTicks();
                }
                return;
            }
            var replay = t.state == PurrTravelState.Replay;
            var paused = t.state == PurrTravelState.Paused || (replay && t.playing == 0);
            bool Can(PurrTravelCan what) => (t.can & what) != 0;

            using (new EditorGUILayout.HorizontalScope(EditorStyles.toolbar))
            {
                using (new EditorGUI.DisabledScope(!Can(PurrTravelCan.Pause)))
                {
                    var pause = GUILayout.Toggle(paused, new GUIContent(paused ? "Paused" : "Pause", paused ? "Resume from the latest tick" : "Pause at the latest tick"),
                        EditorStyles.toolbarButton, GUILayout.Width(60));
                    if (pause != paused)
                    {
                        if (pause) runner.Pause();
                        else runner.Resume();
                    }
                }
                using (new EditorGUI.DisabledScope(!Can(PurrTravelCan.Back)))
                {
                    if (GUILayout.Button(new GUIContent("◀ Back", "Show the previous tick"), EditorStyles.toolbarButton, GUILayout.Width(56))) runner.ShowTick(t.shown - 1);
                }
                using (new EditorGUI.DisabledScope(!Can(PurrTravelCan.Step)))
                {
                    if (GUILayout.Button(new GUIContent("Step ▶", "Show the next tick, or run one at the latest"), EditorStyles.toolbarButton, GUILayout.Width(56))) runner.Step();
                }
                using (new EditorGUI.DisabledScope(!paused || replay))
                {
                    if (GUILayout.Button(new GUIContent("Live", "Resume from the latest tick"), EditorStyles.toolbarButton, GUILayout.Width(40))) runner.Resume();
                }
                GUILayout.Space(8);
                GUILayout.Label(runner.Words(PurrWords.Travel), EditorStyles.miniLabel);
                GUILayout.FlexibleSpace();
            }

            if (t.state != PurrTravelState.None) Timeline(runner, t, paused);

            using (new EditorGUILayout.HorizontalScope())
            {
                using (new EditorGUI.DisabledScope(!Can(PurrTravelCan.Continue)))
                {
                    if (GUILayout.Button(new GUIContent("Continue From Here", "Resume the match from this tick and drop the later ones, for every player"), GUILayout.ExpandWidth(false)))
                    {
                        runner.ContinueFromHere();
                    }
                }
                using (new EditorGUI.DisabledScope(!Can(PurrTravelCan.Save)))
                {
                    if (GUILayout.Button(new GUIContent("Save Recording...", "Save the match from its start as a .purrrec file"), GUILayout.ExpandWidth(false))) Save(runner);
                }
                if (replay)
                {
                    if (GUILayout.Button(new GUIContent("Back to the Match", "Close the recording and return to the paused match"), GUILayout.ExpandWidth(false))) runner.EndReplay();
                }
                else if (GUILayout.Button(new GUIContent("Open Recording...", "Replay a .purrrec file and check that this build gives the same results"), GUILayout.ExpandWidth(false)))
                {
                    Open(runner);
                }
                GUILayout.FlexibleSpace();
            }
            var note = runner.Words(PurrWords.TravelNote);
            if (note.Length > 0) EditorGUILayout.HelpBox(note, t.differs != 0 || t.unreadable != 0 || !string.IsNullOrEmpty(t.refused) ? MessageType.Warning : MessageType.Info);
        }

        // The ticks kept as a bar: the playhead at the tick shown, dragged or clicked to show another
        void Timeline(PurrRunner runner, PurrTravel t, bool paused)
        {
            var rect = GUILayoutUtility.GetRect(10, 28, GUILayout.ExpandWidth(true));
            rect.xMin += 6;
            rect.xMax -= 6;
            rect.yMin += 4;
            rect.yMax -= 4;
            var span = Mathf.Max(1u, t.last - t.first);
            float X(uint tick) => rect.x + rect.width * Mathf.Clamp01((tick - (float)t.first) / span);
            EditorGUI.DrawRect(rect, new Color(0, 0, 0, 0.25f));
            // Ticks before `kept` are made again from the match's start as they're shown: a little slower to reach
            if (t.kept > t.first) EditorGUI.DrawRect(new Rect(rect.x, rect.y, X(t.kept) - rect.x, rect.height), new Color(0.3f, 0.5f, 0.9f, 0.12f));
            EditorGUI.DrawRect(new Rect(X(t.kept), rect.y, rect.xMax - X(t.kept), rect.height), new Color(0.3f, 0.5f, 0.9f, 0.3f));
            if (t.differs != 0) EditorGUI.DrawRect(new Rect(X(t.differs) - 1, rect.y, 2, rect.height), new Color(0.95f, 0.3f, 0.3f));
            EditorGUI.DrawRect(new Rect(rect.xMax - 2, rect.y, 2, rect.height), new Color(0.3f, 0.8f, 0.4f));
            var head = t.state == PurrTravelState.Live ? t.last : t.shown;
            EditorGUI.DrawRect(new Rect(X(head) - 1, rect.y - 3, 3, rect.height + 6), new Color(1f, 0.7f, 0.2f));
            EditorGUIUtility.AddCursorRect(rect, MouseCursor.SlideArrow);

            var e = Event.current;
            if ((e.type == EventType.MouseDown && rect.Contains(e.mousePosition)) || (dragging && e.type == EventType.MouseDrag))
            {
                dragging = true;
                if (!paused) runner.Pause();
                var tick = t.first + (uint)Mathf.RoundToInt(Mathf.Clamp01((e.mousePosition.x - rect.x) / rect.width) * span);
                runner.ShowTick(tick);
                e.Use();
            }
            else if (e.type == EventType.MouseUp && dragging)
            {
                dragging = false;
                e.Use();
            }
        }

        static void Save(PurrRunner runner)
        {
            var path = EditorUtility.SaveFilePanel("Save the match's recording", "", "match.purrrec", "purrrec");
            if (string.IsNullOrEmpty(path)) return;
            if (!runner.SaveRecording(path)) EditorUtility.DisplayDialog("Nothing recorded", "There is no recording yet. Turn on the runner's Time Travel to record the match.", "OK");
        }

        static void Open(PurrRunner runner)
        {
            var path = EditorUtility.OpenFilePanel("Replay a recording", "", "purrrec");
            if (string.IsNullOrEmpty(path) || !File.Exists(path)) return;
            if (!runner.ReplayFile(path) && string.IsNullOrEmpty(runner.travel.refused))
            {
                EditorUtility.DisplayDialog("Not replayed", "The recording couldn't be read.", "OK");
            }
        }
    }
}
