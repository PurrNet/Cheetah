// Builds the player: a Windows player of the arena, windowed, that keeps playing while another window is in
// front. From the menu (Arena > Build the Player) in the open editor, or in a batch editor:
//   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Demo.Editor.DemoPlayer.Batch [-demo-player <the .exe>]
// (node unity/demo.mjs player does that on a copy of the project). Nothing of the game is placed by hand: the
// package's build processor puts it in the player. The player reports nothing to Unity: Player Settings' hardware
// statistics are turned off before it is built, and the project has no Analytics module.

using System;
using System.IO;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;

namespace Demo.Editor
{
    public static class DemoPlayer
    {
        public const string Output = "Builds/Arena/Arena.exe";

        [MenuItem("Arena/Build the Player")]
        static void FromMenu()
        {
            var output = Path.GetFullPath(Output);
            if (Build(output, out var why)) EditorUtility.RevealInFinder(output);
            else EditorUtility.DisplayDialog("The player wasn't built", why, "OK");
        }

        public static void Batch()
        {
            var args = Environment.GetCommandLineArgs();
            var at = Array.IndexOf(args, "-demo-player");
            var output = Path.GetFullPath(at >= 0 && at + 1 < args.Length ? args[at + 1] : Output);
            if (!Build(output, out var why))
            {
                Debug.LogError("[DemoPlayer] " + why);
                EditorApplication.Exit(1);
            }
        }

        public static bool Build(string output, out string why)
        {
            PlayerSettings.productName = "Arena";
            PlayerSettings.companyName = "PurrNet Cheetah Demo";
            PlayerSettings.fullScreenMode = FullScreenMode.Windowed;
            PlayerSettings.defaultScreenWidth = 1024;
            PlayerSettings.defaultScreenHeight = 640;
            PlayerSettings.resizableWindow = true;
            PlayerSettings.runInBackground = true;
            PlayerSettings.SetScriptingBackend(NamedBuildTarget.Standalone, ScriptingImplementation.Mono2x);
            // Player Settings' "Disable HW Statistics", which has no call of its own
            var settings = new SerializedObject(Unsupported.GetSerializedAssetInterfaceSingleton("PlayerSettings"));
            var submit = settings.FindProperty("submitAnalytics");
            if (submit == null)
            {
                why = "the player wasn't built, because this Unity has no submitAnalytics setting to turn off, and the player would send hardware data to Unity";
                return false;
            }
            submit.boolValue = false;
            settings.ApplyModifiedPropertiesWithoutUndo();
            AssetDatabase.SaveAssets();

            var scenes = Array.ConvertAll(Array.FindAll(EditorBuildSettings.scenes, scene => scene.enabled), scene => scene.path);
            var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions
            {
                scenes = scenes,
                locationPathName = output,
                target = BuildTarget.StandaloneWindows64,
                targetGroup = BuildTargetGroup.Standalone,
                options = BuildOptions.None,
            });
            Console.WriteLine($"[DemoPlayer] {report.summary.result}, {report.summary.totalErrors} errors: {output}");
            why = report.summary.result == BuildResult.Succeeded ? "" : $"the build {report.summary.result} with {report.summary.totalErrors} errors. See the Console";
            return report.summary.result == BuildResult.Succeeded;
        }
    }
}
