using System;
using System.Linq;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The window "Make Simulated..." opens (PurrPort): what the porter would do, as `purr port` says it, in the same
    // three parts: each file's diff, what was done and why (what changes who runs code apart, to be read), and what
    // is left for the developer, each refusal with the line to write and a button to its line. Nothing is written
    // until Apply; Port Again asks again of the scripts as they are now.
    public sealed class PurrPortWindow : EditorWindow
    {
        [SerializeField] PortShown shown;
        [SerializeField] string status;     // What Apply did
        Vector2 scroll;
        [NonSerialized] GUIStyle code, added, taken, hunk, wrap, heading;

        /// <summary>
        /// Opens the window with the changes for these scripts and folders. Paths start from the project folder.
        /// </summary>
        public static void Open(string[] paths)
        {
            var port = PurrPort.Port(paths);
            var window = GetWindow<PurrPortWindow>();
            window.shown = port;
            window.status = null;
            window.Show();
        }

        void OnEnable()
        {
            titleContent = PurrWindowIcons.Title<PurrPortWindow>("Make Simulated", "Preview the changes before anything is written");
        }

        void Styles()
        {
            if (code != null) return;
            code = new GUIStyle(EditorStyles.label) { wordWrap = false, richText = false, padding = new RectOffset(4, 4, 0, 0), margin = new RectOffset() };
            var fixedWidth = EditorGUIUtility.Load("Fonts/RobotoMono/RobotoMono-Regular.ttf") as Font;
            if (fixedWidth != null) code.font = fixedWidth;
            var pro = EditorGUIUtility.isProSkin;
            added = new GUIStyle(code);
            added.normal.textColor = pro ? new Color(0.45f, 0.85f, 0.45f) : new Color(0.05f, 0.45f, 0.05f);
            taken = new GUIStyle(code);
            taken.normal.textColor = pro ? new Color(0.95f, 0.5f, 0.5f) : new Color(0.65f, 0.1f, 0.1f);
            hunk = new GUIStyle(code);
            hunk.normal.textColor = pro ? new Color(0.55f, 0.65f, 0.85f) : new Color(0.2f, 0.3f, 0.6f);
            wrap = new GUIStyle(EditorStyles.label) { wordWrap = true, richText = false };
            heading = new GUIStyle(EditorStyles.boldLabel) { wordWrap = true };
        }

        void OnGUI()
        {
            Styles();
            using (new EditorGUILayout.HorizontalScope(EditorStyles.toolbar))
            {
                using (new EditorGUI.DisabledScope(shown == null || shown.Failed || !shown.Changed))
                {
                    var apply = new GUIContent("Apply", "Write these changes. Scripts edited since the preview are skipped");
                    if (GUILayout.Button(apply, EditorStyles.toolbarButton, GUILayout.ExpandWidth(false)))
                    {
                        var written = PurrPort.Apply(shown);
                        status = written.Count > 0 ? $"Written: {string.Join(", ", written)}." : "Nothing was written. See the Console.";
                        shown = null;
                        GUIUtility.ExitGUI();
                    }
                }
                using (new EditorGUI.DisabledScope(shown?.paths == null || shown.paths.Length == 0))
                {
                    if (GUILayout.Button(new GUIContent("Port Again", "Preview again with the scripts as they are now"), EditorStyles.toolbarButton, GUILayout.ExpandWidth(false)))
                    {
                        var paths = shown.paths;
                        shown = PurrPort.Port(paths);
                        status = null;
                        GUIUtility.ExitGUI();
                    }
                }
                GUILayout.FlexibleSpace();
            }
            scroll = EditorGUILayout.BeginScrollView(scroll);
            if (!string.IsNullOrEmpty(status)) EditorGUILayout.HelpBox(status, MessageType.Info);
            if (shown == null)
            {
                if (string.IsNullOrEmpty(status)) GUILayout.Label("Select scripts in the Project window, then Assets > PurrNet Cheetah > Make Simulated.", wrap);
            }
            else if (shown.Failed)
            {
                EditorGUILayout.HelpBox(shown.failed, MessageType.Error);
            }
            else
            {
                Body();
            }
            EditorGUILayout.EndScrollView();
            if (shown != null && !shown.Failed && shown.Changed)
                EditorGUILayout.HelpBox("Nothing is written until Apply. Prefabs and scenes keep their components and Inspector values.", MessageType.None);
        }

        void Body()
        {
            foreach (var file in shown.files)
            {
                string state = !string.IsNullOrEmpty(file.leftAlone) ? "skipped, " + file.leftAlone
                    : !file.changed ? "no changes"
                    : "changed" + (!string.IsNullOrEmpty(file.broughtIn) ? " (also needed: " + file.broughtIn + ")" : "");
                Selectable($"{file.path}: {state}", heading);
                if (file.changed && !string.IsNullOrEmpty(file.diff))
                {
                    using (new EditorGUILayout.VerticalScope(EditorStyles.helpBox))
                    {
                        foreach (var line in file.diff.Split('\n'))
                        {
                            if (line.StartsWith("---", StringComparison.Ordinal) || line.StartsWith("+++", StringComparison.Ordinal) || line.Length == 0) continue;
                            var style = line[0] == '+' ? added : line[0] == '-' ? taken : line[0] == '@' ? hunk : code;
                            Selectable(line, style);
                        }
                    }
                }
            }
            var changes = shown.files.SelectMany(f => (f.changes ?? Array.Empty<PortShownChange>()).Select(c => (f, c))).ToList();
            var runs = changes.Where(x => x.c.changesWhoRuns).ToList();
            if (runs.Count > 0)
            {
                Section("Check who runs these now");
                EditorGUILayout.HelpBox(string.Join("\n", runs.Select(x => $"{x.f.path}:{x.c.line}: {x.c.what}: {x.c.why}")), MessageType.Warning);
            }
            var done = changes.Where(x => !x.c.changesWhoRuns).ToList();
            if (done.Count > 0)
            {
                Section("Done");
                foreach (var (f, c) in done)
                    Selectable($"{f.path}:{c.line}: {c.what}" + (string.IsNullOrEmpty(c.why) ? "" : ": " + c.why), wrap);
            }
            if (shown.csharpErrors != null && shown.csharpErrors.Length > 0)
            {
                Section("For you to fix: these scripts don't compile, so the simulation checks didn't run");
                foreach (var e in shown.csharpErrors) Line(e.path, e.line, $"{e.path}:{e.line}: {e.id}: {e.message}");
            }
            if (!string.IsNullOrEmpty(shown.stopped))
                EditorGUILayout.HelpBox("Not done: " + shown.stopped, MessageType.Warning);
            if (shown.left != null && shown.left.Length > 0)
            {
                Section($"For you to fix ({shown.left.Length})");
                foreach (var l in shown.left)
                {
                    var lines = l.lines ?? Array.Empty<int>();
                    var many = lines.Length > 1 ? (!string.IsNullOrEmpty(l.cause) ? $"`{l.cause}` on {lines.Length} lines: " : $"{lines.Length} lines: ") : "";
                    Line(l.path, lines.Length > 0 ? lines[0] : 0, $"{l.path}:{string.Join(",", lines)}: {l.id}: {many}{l.message}");
                }
            }
            if (shown.offered != null && shown.offered.Length > 0)
            {
                Section("Suggestions, not applied (IDE quick fixes that may change behavior)");
                foreach (var o in shown.offered) Line(o.path, o.line, $"{o.path}:{o.line}: {o.id}: {o.title}: {o.why}");
            }
            if (!shown.Changed && (shown.left == null || shown.left.Length == 0) && (shown.csharpErrors == null || shown.csharpErrors.Length == 0))
                EditorGUILayout.HelpBox(shown.files.Any(f => string.IsNullOrEmpty(f.leftAlone)) ? "These scripts are already simulated." : "Nothing to make simulated.", MessageType.Info);
        }

        static void Section(string title)
        {
            EditorGUILayout.Space();
            GUILayout.Label(title, EditorStyles.boldLabel);
        }

        // A label whose text can be selected and copied, as high as its wrapped text
        static void Selectable(string text, GUIStyle style) =>
            EditorGUI.SelectableLabel(GUILayoutUtility.GetRect(new GUIContent(text), style), text, style);

        // A line of what is left, with a button to the script's line
        void Line(string path, int line, string text)
        {
            using (new EditorGUILayout.HorizontalScope())
            {
                Selectable(text, wrap);
                var script = AssetDatabase.LoadAssetAtPath<MonoScript>(path);
                using (new EditorGUI.DisabledScope(script == null))
                {
                    if (GUILayout.Button(new GUIContent("Open", "Open the script at this line"), GUILayout.ExpandWidth(false)))
                        AssetDatabase.OpenAsset(script, Math.Max(1, line));
                }
            }
        }
    }
}
