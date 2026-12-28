using System;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The editor's half of PurrTelemetry: what it says of the project, and that the project was opened
    static class PurrTelemetryEditor
    {
        const string StartedKey = "PurrNet.Cheetah.TelemetryStarted";
        const string NoticeKey = "PurrNet.Cheetah.TelemetryNotice";

        static string version, project;

        [InitializeOnLoadMethod]
        static void Hook()
        {
            PurrTelemetry.FindProject = () => (PurrProjectSettings.instance.telemetry, Version, Project);
            if (PurrSettings.OnlyReads || SessionState.GetBool(StartedKey, false)) return;
            EditorApplication.delayCall += Started;
        }

        static void Started()
        {
            if (!PurrTelemetry.Allowed() || !PurrProjectSettings.instance.telemetry) return;
            SessionState.SetBool(StartedKey, true);
            if (!EditorPrefs.GetBool(NoticeKey, false))
            {
                EditorPrefs.SetBool(NoticeKey, true);
                Debug.Log("PurrNet Cheetah sends anonymous usage data, such as its version and how many players a match has. " +
                          "Turn it off in Project Settings > PurrNet Cheetah > Privacy. What is sent: https://purrnet.dev/docs/cheetah/telemetry");
            }
            PurrTelemetry.SendStarted();
        }

        internal static string Version => version ??= UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PurrTelemetryEditor).Assembly)?.version ?? "";

        internal static string Project
        {
            get
            {
                if (project != null) return project;
                var settings = Path.Combine(PurrSettings.ProjectFolder, "ProjectSettings", "ProjectSettings.asset");
                return project = File.Exists(settings) ? ProjectOf(File.ReadLines(settings)) : "";
            }
        }

        // The project's id as Lion makes it, so its events of both are one project's: the SHA-256 of Unity's own random
        // id of the project, "" where the settings aren't saved as text
        internal static string ProjectOf(System.Collections.Generic.IEnumerable<string> settings)
        {
            const string Named = "productGUID:";
            var line = settings.Select(l => l.Trim()).FirstOrDefault(l => l.StartsWith(Named, StringComparison.Ordinal));
            var guid = line?.Substring(Named.Length).Trim() ?? "";
            if (guid.Length == 0) return "";
            using var sha = SHA256.Create();
            return string.Concat(sha.ComputeHash(Encoding.UTF8.GetBytes(guid)).Select(b => b.ToString("x2")));
        }
    }
}
