// Builds this project's Windows player in a batch editor, for the players' matches (unity/tests/transports.mjs):
//   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod MatchTransportTests.Editor.MatchPlayerBuild.Build
//       -purr-player <the .exe to write> [-purr-backend mono|il2cpp|coreclr]
// As the identities project's own (Assets/Editor/PlayerBuilds.cs): nothing of the game is placed by hand, and managed
// code is stripped at Unity's highest level. And one thing more, since this player is run with a network in it: it
// is built to send Unity nothing. A project's first settings have Player Settings' "Disable HW Statistics" off
// (submitAnalytics: 1 in ProjectSettings.asset), with which a player may report its machine's hardware to Unity as
// it starts, and a test's player reaches no service: the setting is turned off here, or the player isn't built.

using System;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;

namespace MatchTransportTests.Editor
{
    public static class MatchPlayerBuild
    {
        static string Argument(string name, string otherwise)
        {
            var args = Environment.GetCommandLineArgs();
            var at = Array.IndexOf(args, name);
            return at >= 0 && at + 1 < args.Length ? args[at + 1] : otherwise;
        }

        public static void Build()
        {
            var output = Argument("-purr-player", null);
            if (string.IsNullOrEmpty(output))
            {
                Debug.LogError("MatchPlayerBuild: -purr-player <output> is missing");
                EditorApplication.Exit(2);
                return;
            }
            // (Unity 6000.6 says CoreCLR's name is obsolete, "disabled for now"; it is asked for on Unity 7000 alone)
            var asked = Argument("-purr-backend", "mono");
#pragma warning disable CS0618
            var backend = asked == "il2cpp" ? ScriptingImplementation.IL2CPP : asked == "coreclr" ? ScriptingImplementation.CoreCLR : ScriptingImplementation.Mono2x;
#pragma warning restore CS0618
            var named = NamedBuildTarget.Standalone;
            PlayerSettings.SetScriptingBackend(named, backend);
            PlayerSettings.SetManagedStrippingLevel(named, ManagedStrippingLevel.High);
            PlayerSettings.productName = "Identities";

            // Player Settings' "Disable HW Statistics", which has no call of its own: the setting as the project keeps it
            var settings = new SerializedObject(Unsupported.GetSerializedAssetInterfaceSingleton("PlayerSettings"));
            var submit = settings.FindProperty("submitAnalytics");
            if (submit == null)
            {
                Debug.LogError("MatchPlayerBuild: this Unity's Player Settings have no submitAnalytics to turn off, so the player isn't built: it would report this machine's hardware to Unity as it starts");
                EditorApplication.Exit(2);
                return;
            }
            submit.boolValue = false;
            settings.ApplyModifiedPropertiesWithoutUndo();
            AssetDatabase.SaveAssets();

            var scenes = Array.ConvertAll(Array.FindAll(EditorBuildSettings.scenes, scene => scene.enabled), scene => scene.path);
            var options = new BuildPlayerOptions
            {
                scenes = scenes,
                locationPathName = output,
                target = BuildTarget.StandaloneWindows64,
                targetGroup = BuildTargetGroup.Standalone,
                options = BuildOptions.None,
            };
            var started = DateTime.UtcNow;
            var report = BuildPipeline.BuildPlayer(options);
            var seconds = (DateTime.UtcNow - started).TotalSeconds;
            Console.WriteLine($"[MatchPlayerBuild] windows {backend}: {report.summary.result} in {seconds:0.0} s, {report.summary.totalErrors} errors, hardware statistics {(submit.boolValue ? "on" : "off")}");
            if (report.summary.result != BuildResult.Succeeded) EditorApplication.Exit(1);
        }
    }
}
