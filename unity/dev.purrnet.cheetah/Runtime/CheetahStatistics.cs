// The match's numbers on the screen, as PurrNet's StatisticsManager shows a connection's: drop it in the scene and pick
// a corner. Its values are there for a game's own UI too.

using System;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    /// <summary>Shows the match's ping, bandwidth and resimulated ticks on the screen.</summary>
    [AddComponentMenu("PurrNet Cheetah/Cheetah Statistics")]
    [HelpURL("https://purrnet.dev/docs/cheetah/multiplayer/where-a-match-is-played")]
    public sealed class CheetahStatistics : MonoBehaviour
    {
        public enum Placement { None, TopLeft, TopRight, BottomLeft, BottomRight }

        [Flags]
        public enum Display
        {
            Ping = 1,
            Usage = 2,
            Resimulation = 4,
        }

        [Flags]
        public enum Target
        {
            Editor = 1,
            Build = 2,
        }

        [Range(0.05f, 1f), Tooltip("Seconds between updates.")]
        public float checkInterval = 0.33f;
        [Tooltip("The corner of the screen. With None, nothing is drawn, and the values can still be read from code.")]
        public Placement placement = Placement.TopLeft;
        [Tooltip("Ping: round trip to the host. Usage: data sent and received per second. Resimulation: ticks run again per second after a wrong guess, and times the world had to be sent again because it came out differently here.")]
        public Display displayType = Display.Ping | Display.Usage | Display.Resimulation;
        [Tooltip("Where it is drawn.")]
        public Target displayTarget = Target.Editor | Target.Build;
        public float fontSize = 13f;
        public Color textColor = Color.white;

        /// <summary>Round trip to the host in milliseconds, 0 on the host.</summary>
        public int ping => PurrRunner.current != null ? PurrRunner.current.ping : 0;
        /// <summary>KB sent a second.</summary>
        public float upload { get; private set; }
        /// <summary>KB received a second.</summary>
        public float download { get; private set; }
        /// <summary>Predicted ticks run again a second, after one went otherwise than guessed.</summary>
        public float resimulated { get; private set; }
        /// <summary>Times in this match the host sent the world again because it came out differently here (a desync).</summary>
        public int desyncs { get; private set; }

        const int Padding = 10;
        double lookedAt;
        string text = "";
        GUIStyle style;

        void Update()
        {
            var now = Time.realtimeSinceStartupAsDouble;
            if (now - lookedAt < checkInterval) return;
            lookedAt = now;
            var runner = PurrRunner.current;
            var on = runner != null && runner.running && runner.state == PurrSessionState.Connected;
            var status = on ? runner.status : default;
            desyncs = (int)status.resyncs;
            (upload, download, resimulated) = (status.sentRate / 1024f, status.receivedRate / 1024f, status.againRate);
            text = on ? Text(status) : "";
        }

        string Text(in PurrEmbedStatus status)
        {
            if (placement == Placement.None) return "";
            var lines = "";
            if ((displayType & Display.Ping) != 0) lines += status.server == 1 ? "Ping: host\n" : $"Ping: {ping}ms\n";
            if ((displayType & Display.Usage) != 0) lines += $"Upload: {upload:F2}KB/s\nDownload: {download:F2}KB/s\n";
            if ((displayType & Display.Resimulation) != 0) lines += $"Resimulated: {resimulated:F0} ticks/s\nDesyncs: {desyncs}\n";
            return lines.TrimEnd('\n');
        }

        void OnGUI()
        {
            if (text.Length == 0 || Event.current.type != EventType.Repaint) return;
            if ((displayTarget & (Application.isEditor ? Target.Editor : Target.Build)) == 0) return;
            var right = placement == Placement.TopRight || placement == Placement.BottomRight;
            var bottom = placement == Placement.BottomLeft || placement == Placement.BottomRight;
            style ??= new GUIStyle();
            style.fontSize = Mathf.RoundToInt(fontSize);
            style.normal.textColor = textColor;
            style.alignment = bottom ? right ? TextAnchor.LowerRight : TextAnchor.LowerLeft : right ? TextAnchor.UpperRight : TextAnchor.UpperLeft;
            style.Draw(new Rect(Padding, Padding, Screen.width - Padding * 2, Screen.height - Padding * 2), text, false, false, false, false);
        }
    }
}
