using System;
using System.IO;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // Builds this project's player in a batch editor, as File > Build does, for the package's player tests
    // (unity/tests/players.mjs):
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.PlayerBuilds.Build
    //       -purr-player <output> [-purr-target windows|linux|webgl|android|ios] [-purr-backend mono|il2cpp|coreclr] [-purr-menu]
    // -purr-menu puts an empty Menu scene first in the list, for the build alone (Assets/Record/MenuRecord.cs), and
    // -purr-kept with it the Attic and Loft scenes last (Assets/Record/KeptRecord.cs)
    // Nothing of the game is placed by hand: the package's build processor does it (PurrPlayerBuild). Managed code is
    // stripped at Unity's highest level, so what the game needs kept is kept by the package or isn't there.
    public static class PlayerBuilds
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
                Debug.LogError("PlayerBuilds: -purr-player <output> is missing");
                EditorApplication.Exit(2);
                return;
            }
            var kind = Argument("-purr-target", "windows");
            // Unity 7000's desktop players are CoreCLR's alone, and Unity 6000's have none of it (6000.6 says the name
            // is obsolete, "disabled for now"; it is asked for on 7000 alone)
            var asked = Argument("-purr-backend", "mono");
#pragma warning disable CS0618
            var backend = asked == "il2cpp" ? ScriptingImplementation.IL2CPP : asked == "coreclr" ? ScriptingImplementation.CoreCLR : ScriptingImplementation.Mono2x;
#pragma warning restore CS0618
            BuildTarget target;
            NamedBuildTarget named;
            switch (kind)
            {
                case "windows":
                    target = BuildTarget.StandaloneWindows64;
                    named = NamedBuildTarget.Standalone;
                    break;
                case "linux": // From any system's editor with Linux Build Support
                    target = BuildTarget.StandaloneLinux64;
                    named = NamedBuildTarget.Standalone;
                    break;
                case "webgl":
                    target = BuildTarget.WebGL;
                    named = NamedBuildTarget.WebGL;
                    backend = ScriptingImplementation.IL2CPP; // The only one a WebGL player has
                    // Its files as they are, for a server that knows nothing of Unity's compressed ones
                    PlayerSettings.WebGL.compressionFormat = WebGLCompressionFormat.Disabled;
                    PlayerSettings.WebGL.decompressionFallback = false;
                    break;
                case "android":
                    target = BuildTarget.Android;
                    named = NamedBuildTarget.Android;
                    backend = ScriptingImplementation.IL2CPP; // Both of Android's 64-bit CPUs need it
                    PlayerSettings.Android.targetArchitectures = AndroidArchitecture.ARM64;
                    break;
                case "ios":
                    // An Xcode project, which a Mac builds: the editor of any system writes it
                    target = BuildTarget.iOS;
                    named = NamedBuildTarget.iOS;
                    backend = ScriptingImplementation.IL2CPP;
                    break;
                default:
                    Debug.LogError($"PlayerBuilds: -purr-target {kind} isn't windows, linux, webgl, android or ios");
                    EditorApplication.Exit(2);
                    return;
            }
            PlayerSettings.SetScriptingBackend(named, backend);
            PlayerSettings.SetManagedStrippingLevel(named, ManagedStrippingLevel.High);
            PlayerSettings.productName = "Identities";
            var development = Array.IndexOf(Environment.GetCommandLineArgs(), "-purr-development") >= 0;
            var ticked = development;
#if UNITY_7000_0_OR_NEWER
            // A development build is the Debug variant's, whatever Development Build says (PurrPlayerBuild.IsDevelopment)
            PlayerSettings.SetManagedCodeVariant(named, development ? ManagedCodeVariant.Debug : ManagedCodeVariant.Release);
            ticked = Array.IndexOf(Environment.GetCommandLineArgs(), "-purr-release") >= 0;
#endif
            var listed = EditorBuildSettings.scenes;
            const string menu = "Assets/Scenes/Menu.unity";
            var opensInMenu = Array.IndexOf(Environment.GetCommandLineArgs(), "-purr-menu") >= 0;
            if (opensInMenu)
            {
                EditorSceneManager.SaveScene(EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single), menu);
                var with = new System.Collections.Generic.List<EditorBuildSettingsScene> { new EditorBuildSettingsScene(menu, true) };
                with.AddRange(listed);
                if (Array.IndexOf(Environment.GetCommandLineArgs(), "-purr-kept") >= 0)
                {
                    foreach (var scene in new[] { "Attic", "Loft", "Office" }) with.Add(new EditorBuildSettingsScene($"Assets/Scenes/{scene}.unity", true));
                }
                EditorBuildSettings.scenes = with.ToArray();
                AssetDatabase.SaveAssets(); // purr reads the file
            }
            var scenes = Array.ConvertAll(Array.FindAll(EditorBuildSettings.scenes, scene => scene.enabled), scene => scene.path);
            var options = new BuildPlayerOptions
            {
                scenes = scenes,
                locationPathName = output,
                target = target,
                targetGroup = BuildPipeline.GetBuildTargetGroup(target),
                options = ticked ? BuildOptions.Development : BuildOptions.None,
            };
            var started = DateTime.UtcNow;
            var report = BuildPipeline.BuildPlayer(options);
            var seconds = (DateTime.UtcNow - started).TotalSeconds;
            Console.WriteLine($"[PlayerBuilds] {kind} {backend}: {report.summary.result} in {seconds:0.0} s, {report.summary.totalErrors} errors");
            if (opensInMenu)
            {
                EditorBuildSettings.scenes = listed;
                AssetDatabase.DeleteAsset(menu);
                AssetDatabase.SaveAssets();
            }
            if (report.summary.result != BuildResult.Succeeded) EditorApplication.Exit(1);
        }
    }
}
