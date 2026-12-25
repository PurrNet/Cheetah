using System;
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The game's schedule in a window (Tools > PurrNet Cheetah > Schedule): purr's own text of it (PurrSchedule),
    // where each name the game declares is a link to the line that writes it. It is asked for as the window opens
    // and again after each build of the game, while the editor goes on. Only the lines in view are drawn, so a game
    // of a thousand systems scrolls as one of five. Under the schedule, the shown lines of the game's simulated
    // classes (PurrSchedule.ShownLines), which no tick runs.
    public sealed class PurrScheduleWindow : EditorWindow
    {
        const string MenuPath = "Tools/PurrNet Cheetah/Schedule";
        const float Pad = 6;

        Vector2 scroll;
        // Made as the window first draws, and again after the scripts load
        [NonSerialized] GUIStyle plain, link;
        [NonSerialized] float bar, letter, row; // A "|" and a letter in the window's font, and a line's height
        [NonSerialized] IReadOnlyList<PurrSpan[]> measured;
        [NonSerialized] int widest; // The longest line's letters: how far there is to scroll
        [NonSerialized] double lookedAt;

        [MenuItem(MenuPath, false, 103)]
        public static void ShowWindow()
        {
            var window = GetWindow<PurrScheduleWindow>();
            window.Show();
        }

        void OnEnable()
        {
            titleContent = PurrWindowIcons.Title<PurrScheduleWindow>("Schedule", "Shows the order systems run in each tick, and why");
            EditorApplication.update += Follow;
        }

        void OnDisable()
        {
            EditorApplication.update -= Follow;
        }

        // Between the editor's frames: takes purr's answer as it comes, and asks again once the game was built again
        internal void Follow()
        {
            if (PurrSchedule.Running)
            {
                if (PurrSchedule.Poll()) Repaint();
                return;
            }
            if (EditorApplication.timeSinceStartup - lookedAt < 0.25) return;
            lookedAt = EditorApplication.timeSinceStartup;
            if (!PurrSchedule.Outdated) return;
            PurrSchedule.Start();
            Repaint();
        }

        void Styles()
        {
            if (plain != null) return;
            plain = new GUIStyle(EditorStyles.label)
            {
                wordWrap = false,
                richText = false,
                alignment = TextAnchor.MiddleLeft,
                clipping = TextClipping.Overflow,
                padding = new RectOffset(),
                margin = new RectOffset(),
            };
            // The editor's own fixed-width font, as purr's text is laid out in columns; without it the columns are
            // ragged and every piece is still measured as drawn
            var fixedWidth = EditorGUIUtility.Load("Fonts/RobotoMono/RobotoMono-Regular.ttf") as Font;
            if (fixedWidth != null) plain.font = fixedWidth;
            link = new GUIStyle(plain);
            var colour = EditorStyles.linkLabel.normal.textColor;
            link.normal.textColor = link.hover.textColor = link.active.textColor = link.focused.textColor = colour;
            bar = plain.CalcSize(new GUIContent("|")).x;
            letter = Width("MMMMMMMMMM") / 10;
            row = Mathf.Ceil(plain.lineHeight) + 2;
        }

        // How wide a piece is drawn: measured with a mark after it, so the spaces it ends with count
        float Width(string text)
        {
            return plain.CalcSize(new GUIContent(text + "|")).x - bar;
        }

        void OnGUI()
        {
            Styles();
            using (new EditorGUILayout.HorizontalScope(EditorStyles.toolbar))
            {
                var again = new GUIContent("Refresh", "Get the schedule of the game as it is now");
                if (GUILayout.Button(again, EditorStyles.toolbarButton, GUILayout.ExpandWidth(false))) PurrSchedule.Start();
                var copy = new GUIContent("Copy", "Copy the schedule's text");
                if (GUILayout.Button(copy, EditorStyles.toolbarButton, GUILayout.ExpandWidth(false))) EditorGUIUtility.systemCopyBuffer = PurrSchedule.AllText;
                GUILayout.Label(PurrSchedule.Running ? "loading" : PurrSchedule.State, EditorStyles.miniLabel);
                GUILayout.FlexibleSpace();
            }
            var lines = PurrSchedule.All;
            if (!ReferenceEquals(lines, measured))
            {
                measured = lines;
                widest = 0;
                foreach (var line in lines)
                {
                    var letters = 0;
                    foreach (var span in line) letters += span.text.Length;
                    widest = Mathf.Max(widest, letters);
                }
            }
            var view = GUILayoutUtility.GetRect(0, 0, GUILayout.ExpandWidth(true), GUILayout.ExpandHeight(true));
            var all = new Rect(0, 0, Pad * 2 + widest * letter, Pad * 2 + lines.Count * row);
            scroll = GUI.BeginScrollView(view, scroll, all);
            var first = Mathf.Max(0, Mathf.FloorToInt((scroll.y - Pad) / row));
            var last = Mathf.Min(lines.Count - 1, Mathf.CeilToInt((scroll.y + view.height - Pad) / row));
            for (var i = first; i <= last; i++)
            {
                var x = Pad;
                foreach (var span in lines[i])
                {
                    var at = new Rect(x, Pad + i * row, Width(span.text), row);
                    x += at.width;
                    if (!span.place.Known)
                    {
                        GUI.Label(at, span.text, plain);
                        continue;
                    }
                    if (GUI.Button(at, new GUIContent(span.text, span.tip ?? span.place.ToString()), link)) PurrSchedule.Open(span.place);
                    EditorGUIUtility.AddCursorRect(at, MouseCursor.Link);
                }
            }
            GUI.EndScrollView();
        }
    }
}
