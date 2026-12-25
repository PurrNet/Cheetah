using System;
using System.Linq;
using System.IO;
using System.Reflection;
using System.Threading;
using System.Threading.Tasks;
using PurrNet.Transports;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;
using Constants = PurrNet.Utils.ApplicationConstants;

// This editor script is copied only into the isolated player build project.
public static class PlayerRegistration
{
    // Both credentials are throwaway and the only HTTP destination in this
    // test is the fixture. Even with both available, a refused publisher
    // cannot retry with the signed-in member's authority.
    static void CheckPublisher(string project)
    {
        const string variable = "PURR_CONSENSUS_PUBLISHER_TOKEN";
        const string trial = "PURR_CONSENSUS_TEST_PROJECT";
        const string website = "PurrServices.serverUrl";
        const string api = "PURRNET_API";
        var token = Environment.GetEnvironmentVariable(variable);
        if (token == null) return;
        var registration = Type.GetType("PurrNet.Cheetah.Unity.PurrConsensusRegistration, PurrNet.Cheetah.Runtime", true);
        const BindingFlags flags = BindingFlags.Static | BindingFlags.NonPublic, own = BindingFlags.Instance | BindingFlags.NonPublic;
        var player = registration.GetMethod("CapturePlayer", flags);
        object Capture(string key) => player.Invoke(null, new object[] { key, null });
        (string word, string why) Register(object from, string what) =>
            ((Task<(string, string)>)registration.GetMethod("Register", own).Invoke(from, new object[] { what, CancellationToken.None })).GetAwaiter().GetResult();
        var publisher = Capture(project);
        if (publisher == null || Capture(PurrServicesProjectLink.projectKey) != null)
            throw new InvalidOperationException("The publisher must use the Player Builds project.");
        var build = new string('d', 64);
        var windows = build + " --players 8 --platform windows";
        var denial = Register(publisher, windows);
        if (denial.word != "access" || !denial.why.Contains("publisher token"))
            throw new InvalidOperationException("A denied publisher must have actionable setup instructions: " + denial);
        // The registry holds this to a metadata-only request, by the Editor session (routes.mjs)
        var member = registration.GetMethod("Capture", flags).Invoke(null, new object[] { project, true });
        var error = ((Task<string>)registration.GetMethod("RegisterMatch", flags).Invoke(null, new object[] { member, build, 8u, CancellationToken.None }))
            .GetAwaiter().GetResult();
        if (error != null) throw new InvalidOperationException("Play Mode must use a separate metadata-only Editor session: " + error);

        // Check the production origin restriction without making a request.
        // No real Editor session is consulted with an explicit publisher.
        var hadWebsite = Constants.TryGet(website, out var previous);
        try
        {
            Environment.SetEnvironmentVariable(variable, "pcp_" + new string('a', 64));
            if (Capture(project) != null) throw new InvalidOperationException("The fixture accepted another token.");
            Environment.SetEnvironmentVariable(trial, null);
            Constants.Set(website, "https://balancer.invalid");
            if (Capture(project) != null) throw new InvalidOperationException("A custom site received publisher authority.");
            Constants.Set(website, "https://purrnet.dev");
            var uploads = registration.GetField("canUpload", own);
            var canonical = Capture(project);
            if (canonical == null || !(bool)uploads.GetValue(canonical)) throw new InvalidOperationException("purrnet.dev doesn't get a player's replay file.");
            Constants.Set(website, "https://other.invalid");
            Environment.SetEnvironmentVariable(variable, null);
            var custom = Capture(project);
            if (custom == null || (bool)uploads.GetValue(custom)) throw new InvalidOperationException("A custom site received upload authority.");
            // The fixture's address, though purr refuses each of these before it asks anywhere
            Environment.SetEnvironmentVariable(api, "http://127.0.0.1:" + Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_REGISTRY") + "/api");
            foreach (var invalid in new[] { "pcp_" + new string('A', 64), "invalid" })
            {
                Environment.SetEnvironmentVariable(variable, invalid);
                var refusal = Register(Capture(project), windows);
                if (refusal.word != "publisher" || !refusal.why.Contains(variable) || refusal.why.Contains(invalid))
                    throw new InvalidOperationException("An invalid publisher must be refused, without its token: " + refusal.word);
            }
        }
        finally
        {
            Environment.SetEnvironmentVariable(api, null);
            Environment.SetEnvironmentVariable(variable, token);
            Environment.SetEnvironmentVariable(trial, project);
            if (hadWebsite) Constants.Set(website, previous);
            else Constants.Delete(website);
        }
    }

    // Use the Inspector's actual optional bridge to the Cheetah package.
    // Nothing in the player can read this setting or change it.
    static void CheckReplay(string project)
    {
        var inspector = Type.GetType("PurrNet.Editor.PurrTransportInspector, PurrNet.Editor", true);
        var reader = (Delegate)inspector.GetField("_readReplay", BindingFlags.Static | BindingFlags.NonPublic).GetValue(null);
        (bool? enabled, string url, string message) Read(string key) =>
            ((Task<(bool?, string, string)>)reader.DynamicInvoke(key)).GetAwaiter().GetResult();
        if (Read(PurrServicesProjectLink.projectKey).enabled.HasValue)
            throw new InvalidOperationException("The Editor override used the build project's policy.");
        var url = "http://127.0.0.1:" + Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_REGISTRY") +
            "/dashboard/0123456789abcdef01234567/relay#independent-replay";
        var on = Read(project);
        var off = Read(project);
        if (on.enabled != true || on.url != url || on.message.Contains("opt out") || !on.message.Contains("unavailable") ||
            off.enabled != false || off.url != url || !off.message.Contains("metadata") ||
            !off.message.Contains("suspended") || !off.message.Contains("rooms can still open"))
            throw new InvalidOperationException("The Inspector did not read the project's replay status.");
        for (int i = 0; i < 5; ++i)
        {
            var invalid = Read(project);
            if (invalid.enabled.HasValue || invalid.url != null || string.IsNullOrEmpty(invalid.message))
                throw new InvalidOperationException("Invalid replay response displayed as a project setting.");
        }
        var available = Read(project);
        if (available.enabled != true || available.url != url || !available.message.Contains("Player builds upload") || available.message.Contains("opt out") ||
            !available.message.Contains("Play Mode registers metadata only") ||
            !available.message.Contains("start while") || !available.message.Contains("remain unverified"))
            throw new InvalidOperationException("The Inspector must distinguish room admission from replay verification.");
    }

    public static void Build() => BuildPlayer(true);

    // Both players use this exact build. No project link or hosted scene
    // is present during compilation. The fixture configures play at run time.
    public static void Standalone() => StandalonePlayer(false);
    public static void Integrated() => StandalonePlayer(true);

    static void StandalonePlayer(bool integrated)
    {
        if (!Application.isBatchMode || PurrServicesProjectLink.isBuildLinked) throw new InvalidOperationException();
        const string scene = "Assets/Trial.unity";
        if (!EditorSceneManager.SaveScene(EditorSceneManager.NewScene(NewSceneSetup.EmptyScene), scene))
            throw new IOException(scene);
        var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions
        {
            scenes = new[] { scene },
            extraScriptingDefines = integrated ? new[] { "PURR_CONSENSUS_PLAYER_TRIAL" } : Array.Empty<string>(),
            locationPathName = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_OUTPUT"),
            target = BuildTarget.StandaloneWindows64,
            targetGroup = BuildTargetGroup.Standalone,
        });
        if (report.summary.result != BuildResult.Succeeded) throw new BuildFailedException("Player build failed.");
    }

    // The local service grants real permissions. Leave all deliberate
    // denials, metadata probes and repeats to the fixture above.
    public static void Publish() => BuildPlayer(false);

    public static void Pilot() => BuildPlayer(false, true);

    static void BuildPlayer(bool probes, bool pilot = false)
    {
        string project = Environment.GetEnvironmentVariable(pilot ? "PURR_TRIAL_PROJECT" : "PURR_CONSENSUS_TEST_PROJECT");
        if (!Application.isBatchMode || string.IsNullOrEmpty(project)) throw new InvalidOperationException();
        if (!probes && string.IsNullOrEmpty(Environment.GetEnvironmentVariable("PURR_CONSENSUS_PUBLISHER_TOKEN")))
            throw new InvalidOperationException("The local publication test requires a CI publisher.");
        Constants.Set(PurrServicesProjectLink.KeyBuildApiKey, project);
        Constants.Set(PurrServicesProjectLink.KeyEditorOverride, "true");
        Constants.Set(PurrServicesProjectLink.KeyEditorApiKey, "pk_pub_" + new string('b', 64));
        if (probes)
        {
            CheckReplay(PurrServicesProjectLink.buildProjectKey);
            CheckPublisher(PurrServicesProjectLink.buildProjectKey);
        }
        const string first = "Assets/First.unity", second = "Assets/Hosted.unity";
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
        if (!EditorSceneManager.SaveScene(scene, first)) throw new IOException(first);
        var root = new GameObject("Inactive");
        root.SetActive(false);
        using (var settings = new SerializedObject(root.AddComponent<PurrTransport>()))
        {
            var mode = settings.FindProperty("_hostingMode");
            if (mode.enumNames[mode.enumValueIndex] != "Consensus") throw new InvalidOperationException("Expected Consensus.");
            settings.FindProperty("_masterServer").stringValue = pilot ? "https://purrtransport.purrservers.com/" : "https://balancer.invalid/";
            settings.ApplyModifiedPropertiesWithoutUndo();
        }
        if (!EditorSceneManager.SaveScene(scene, second)) throw new IOException(second);
        var options = new BuildPlayerOptions
        {
            scenes = new[] { first, second },
            locationPathName = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_OUTPUT"),
            target = BuildTarget.StandaloneWindows64,
            targetGroup = BuildTargetGroup.Standalone,
        };
        for (int i = 0; i < (probes ? 2 : 1); ++i)
        {
            var report = BuildPipeline.BuildPlayer(options);
            if (report.summary.result != BuildResult.Succeeded) throw new BuildFailedException("Player build failed.");
        }
        if (!probes || Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_LOCAL") != "1") return;
        // A cached hosted scene cannot authorize a build after changing to
        // local play. This project key would fail any registration attempt.
        Constants.Set(PurrServicesProjectLink.KeyBuildApiKey, "pk_pub_" + new string('c', 64));
        scene = EditorSceneManager.OpenScene(second);
        var local = scene.GetRootGameObjects()[0].GetComponent<PurrTransport>();
        using (var settings = new SerializedObject(local))
        {
            settings.FindProperty("_masterServer").stringValue = "http://127.0.0.1:1234/";
            settings.ApplyModifiedPropertiesWithoutUndo();
        }
        if (!EditorSceneManager.SaveScene(scene, second)) throw new IOException(second);
        if (BuildPipeline.BuildPlayer(options).summary.result != BuildResult.Succeeded)
            throw new BuildFailedException("A local build tried to register the old hosted scene.");
    }
}
