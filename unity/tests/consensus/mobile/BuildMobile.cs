using System;
using System.IO;
using PurrNet.Transports;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Player;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;

public static class BuildMobile
{
    public static void Run()
    {
        var target = EditorUserBuildSettings.activeBuildTarget;
        var output = Environment.GetEnvironmentVariable("PURR_MOBILE_TRIAL_OUTPUT");
        if (!Application.isBatchMode || PurrServicesProjectLink.isBuildLinked || string.IsNullOrEmpty(output))
            throw new InvalidOperationException("Use an unlinked, disposable test project.");
        var group = BuildPipeline.GetBuildTargetGroup(target);
        var named = NamedBuildTarget.FromBuildTargetGroup(group);
        switch (target)
        {
            case BuildTarget.Android:
                PlayerSettings.Android.targetArchitectures = AndroidArchitecture.ARM64;
                EditorUserBuildSettings.buildAppBundle = false;
                break;
            case BuildTarget.iOS:
            case BuildTarget.StandaloneWindows64:
                break;
            default:
                throw new InvalidOperationException("Select Android, iOS or the Windows loopback rehearsal.");
        }
        bool desktop = target == BuildTarget.StandaloneWindows64;
        if (!desktop)
        {
            PlayerSettings.SetApplicationIdentifier(named, "dev.purrnet.tests.consensus");
            PlayerSettings.SetScriptingBackend(named, ScriptingImplementation.IL2CPP);
            PlayerSettings.SetManagedStrippingLevel(named, ManagedStrippingLevel.High);
        }
        string[] defines = desktop ? new[] { "PURR_MOBILE_TRIAL", "PURR_CONSENSUS_PLAYER_TRIAL" }
                                   : new[] { "PURR_MOBILE_TRIAL" };
        if (Environment.GetEnvironmentVariable("PURR_MOBILE_TRIAL_SCRIPTS") == "1")
        {
            Directory.CreateDirectory(output);
            var result = PlayerBuildInterface.CompilePlayerScripts(new ScriptCompilationSettings
            {
                target = target, group = group, extraScriptingDefines = defines
            }, output);
            if (result.assemblies == null || !File.Exists(Path.Combine(output, "Assembly-CSharp.dll")))
                throw new BuildFailedException("Missing the test player scripts.");
            return;
        }
        const string scene = "Assets/Trial.unity";
        if (!EditorSceneManager.SaveScene(EditorSceneManager.NewScene(NewSceneSetup.EmptyScene), scene))
            throw new IOException(scene);
        var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions
        {
            scenes = new[] { scene }, locationPathName = output,
            target = target, targetGroup = group,
            extraScriptingDefines = defines,
        });
        if (report.summary.result != BuildResult.Succeeded) throw new BuildFailedException("Trial build failed.");
    }
}
