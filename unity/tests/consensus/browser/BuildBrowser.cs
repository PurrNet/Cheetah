using System;
using PurrNet.Transports;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;
using Constants = PurrNet.Utils.ApplicationConstants;

public static class BuildBrowser
{
    public static void Run()
    {
        var project = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT");
        if (!Application.isBatchMode || EditorUserBuildSettings.activeBuildTarget != BuildTarget.WebGL ||
            string.IsNullOrEmpty(project) || string.IsNullOrEmpty(Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_REGISTRY")))
            throw new InvalidOperationException("Use the disposable WebGL trial project.");
        Constants.Set(PurrServicesProjectLink.KeyBuildApiKey, project);
        Constants.Set(PurrServicesProjectLink.KeyEditorOverride, "true");
        Constants.Set(PurrServicesProjectLink.KeyEditorApiKey, "pk_pub_" + new string('c', 64));
        const string scene = "Assets/Trial.unity";
        var trial = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
        var profile = new GameObject("Hosted consensus profile");
        profile.SetActive(false);
        profile.AddComponent<PurrTransport>().masterServer = "https://balancer.invalid/";
        if (!EditorSceneManager.SaveScene(trial, scene))
            throw new BuildFailedException("Unable to save the trial scene.");
        PlayerSettings.WebGL.compressionFormat = WebGLCompressionFormat.Disabled;
        PlayerSettings.WebGL.decompressionFallback = false;
        var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions
        {
            scenes = new[] { scene }, locationPathName = Environment.GetEnvironmentVariable("PURR_BROWSER_TRIAL"),
            target = BuildTarget.WebGL, targetGroup = BuildTargetGroup.WebGL
        });
        if (report.summary.result != BuildResult.Succeeded) throw new BuildFailedException("Browser trial build failed.");
    }
}
