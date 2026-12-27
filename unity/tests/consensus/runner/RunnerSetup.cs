// Editor steps of runner.mjs's: the hosting mode a project has, and the player's build.
using System;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Threading.Tasks;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;

public static class RunnerSetup
{
    const string Settings = "ProjectSettings/PurrCheetahProject.asset";
    const string Room = "Assets/Room.unity";

    static void Check(bool right, string what)
    {
        if (!right) throw new InvalidOperationException(what);
    }

    // The package came to a project with nothing simulated
    public static void New()
    {
        var project = PurrProjectSettings.instance;
        Check(project.Hosting == PurrHostingMode.Consensus, "A new project isn't Consensus");
        Check(!File.Exists(Settings), "A hosting mode nobody picked was saved");
        project.Hosting = PurrHostingMode.PlayerHosted;
        project.projectKey = "pk_pub_" + new string('a', 64);
        Check(project.Hosting == PurrHostingMode.PlayerHosted, "Linking a project changed the mode picked");
        project.projectKey = "";
        project.Hosting = PurrHostingMode.Consensus; // Picked: what the steps after this one have
        project.Save();
        var added = new GameObject("Purr").AddComponent<PurrRunner>();
        Check(added.hostingMode == PurrHostingMode.ProjectDefault, "A runner added in the editor doesn't follow the project");
        var inspector = Editor.CreateEditor(added);
        Check(inspector.GetType().Name == "PurrRunnerEditor", "The runner has no Inspector of its own");
        UnityEngine.Object.DestroyImmediate(inspector);
        UnityEngine.Object.DestroyImmediate(added.gameObject);
        Console.WriteLine("Runner rooms passed New");
    }

    // What another editor saved is read back
    public static void Kept()
    {
        Check(PurrProjectSettings.instance.Hosting == PurrHostingMode.Consensus, "The saved hosting mode wasn't read");
        Check(PurrProjectSettings.instance.projectKey == "pk_kept" && PurrProjectSettings.instance.region == "france", "The saved project key or region wasn't read");
        Console.WriteLine("Runner rooms passed Kept");
    }

    // Signing in and linking a project with nothing of PurrNet's, against runner.mjs's stand-in for purrnet.dev, whose
    // sign-in page is this step
    public static async void Account()
    {
        try
        {
            await SignInAndLink();
            Console.WriteLine("Runner rooms passed Account");
            EditorApplication.Exit(0);
        }
        catch (Exception e)
        {
            Debug.LogException(e);
            EditorApplication.Exit(1);
        }
    }

    static async Task Until(Func<bool> done, string what)
    {
        var ends = DateTime.UtcNow.AddSeconds(20);
        while (!done())
        {
            Check(DateTime.UtcNow < ends, $"{what}: busy={PurrAccount.Busy} problem={PurrAccount.Problem}");
            await Task.Delay(20);
        }
    }

    static async Task SignInAndLink()
    {
        var site = "http://127.0.0.1:" + Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_REGISTRY");
        var project = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT");
        var account = Environment.GetEnvironmentVariable("PURR_ROOMS_ACCOUNT");
        var settings = PurrProjectSettings.instance;
        settings.projectKey = settings.projectName = "";
        Check(!PurrAccount.SignedIn && PurrAccount.LinkLabel == "Sign In & Link Free Project", "Signed in before anyone was");
        Check(PurrConsensusRegistration.Capture(project) != null, "The fixture isn't there");

        string page = null;
        PurrAccount.open = url => page = url;
        PurrAccount.Link();
        Check(PurrAccount.WaitsForBrowser && page.StartsWith(site + "/auth/unity?port=", StringComparison.Ordinal), "The browser wasn't sent to sign in: " + page);
        var editor = "http://localhost:" + page.Substring(page.IndexOf('=') + 1) + "/?key=";
        using var client = new HttpClient();
        async Task<int> Page(string origin, string key, HttpMethod method)
        {
            using var request = new HttpRequestMessage(method, editor + key);
            if (origin != null) request.Headers.Add("Origin", origin);
            using var response = await client.SendAsync(request);
            return (int)response.StatusCode;
        }
        Check(await Page("https://example.invalid", account, HttpMethod.Get) == 403, "Another site's page signed the editor in");
        Check(await Page(null, account, HttpMethod.Get) == 403, "A request with no page signed the editor in");
        Check(await Page(site, account, HttpMethod.Options) == 204, "The page's preflight was refused");
        Check(await Page(site, "pk_pub_" + new string('a', 64), HttpMethod.Get) == 400, "A key of no account signed the editor in");
        Check(PurrAccount.WaitsForBrowser && !PurrAccount.SignedIn, "A refused page ended the sign-in");
        Check(await Page(site, account, HttpMethod.Get) == 200, "The page's key was refused");
        await Until(() => settings.projectKey == project, "linked");
        Check(PurrAccount.SignedIn && PurrAccount.Busy == null && PurrAccount.Problem == null, "Signed in and linked: " + PurrAccount.Problem);
        Check(settings.projectName == Application.productName, "The project has the game's name: " + settings.projectName);
        Check(File.ReadAllText(Settings).Contains(project), "The link wasn't saved");
        Check(!File.ReadAllText(Settings).Contains(account), "The account's key was saved in the project");

        PurrAccount.Unlink();
        Check(settings.projectKey == "" && !File.ReadAllText(Settings).Contains(project), "Unlinking kept the key");
        PurrAccount.Link(); // The account has its free projects by now
        await Until(() => PurrAccount.Busy == null, "refused");
        Check(PurrAccount.Problem.Contains("used your 1 free projects"), "purrnet.dev's own reason isn't said: " + PurrAccount.Problem);
        PurrAccount.List();
        await Until(() => PurrAccount.Projects != null, "listed");
        Check(PurrAccount.Problem == null && PurrAccount.Projects.Count == 2, "A project with no public key is offered: " + PurrAccount.Projects.Count);
        PurrAccount.Use(PurrAccount.Projects[1]);
        Check(settings.projectKey == project && settings.projectName == "A team's" && PurrAccount.Projects == null, "An existing project wasn't linked");

        PurrAccount.Link(); // The next answer of the fixture's is 401
        await Until(() => PurrAccount.Busy == null, "revoked");
        Check(!PurrAccount.SignedIn && PurrAccount.Problem.Contains("Sign in again"), "A revoked sign-in: " + PurrAccount.Problem);
        page = null;
        PurrAccount.List(); // Signed out, a developer with a project already signs in and picks it: none is made
        Check(PurrAccount.WaitsForBrowser && page != null, "Use Existing didn't sign in first");
        editor = "http://localhost:" + page.Substring(page.IndexOf('=') + 1) + "/?key=";
        Check(await Page(site, account, HttpMethod.Get) == 200, "The page's key was refused");
        await Until(() => PurrAccount.Projects != null, "listed after signing in");
        Check(settings.projectKey == project && PurrAccount.Projects.Count == 2, "Signing in to pick a project linked another");
        PurrAccount.SignIn();
        PurrAccount.Cancel();
        Check(PurrAccount.Busy == null, "Cancelled");
        settings.projectKey = settings.projectName = "";
        settings.Save();
    }

    // It has simulated classes and no saved setting: a project from before
    public static void Old()
    {
        Check(!File.Exists(Settings), "The step before left the setting");
        Check(PurrProjectSettings.instance.Hosting == PurrHostingMode.Consensus, "A project that picked no mode isn't Consensus");
        Check(!File.Exists(Settings), "An existing project's settings were written");
        var scene = EditorSceneManager.OpenScene(Room);
        var runner = scene.GetRootGameObjects().Select(o => o.GetComponent<PurrRunner>()).Single(r => r != null);
        Check(runner.hostingMode == PurrHostingMode.ProjectDefault, "A runner saved before the field doesn't follow the project");
        Console.WriteLine("Runner rooms passed Old");
    }

    // Build Settings': First, which a match starts with by itself, Race and Side, levels a menu would load, and the menu
    public static void Scenes()
    {
        var placed = Type.GetType("Placed, RunnerRooms", true);
        var paths = new[] { "Assets/First.unity", "Assets/Race.unity", "Assets/Side.unity", "Assets/Menu.unity" };
        foreach (var path in paths)
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
            if (path != "Assets/Menu.unity") new GameObject("Placed").AddComponent(placed); // A menu simulates nothing
            if (!EditorSceneManager.SaveScene(scene, path)) throw new IOException(path);
        }
        EditorBuildSettings.scenes = paths.Select(path => new EditorBuildSettingsScene(path, true)).ToArray();
        AssetDatabase.SaveAssets();
        Console.WriteLine("Runner rooms passed Scenes");
    }

    public static void Player()
    {
        Runner();
        Console.WriteLine("Runner rooms passed Player");
    }

    // The same player where purrnet.dev doesn't register it
    public static void Refused()
    {
        Runner();
        Console.WriteLine("Runner rooms passed Refused");
    }

    static void Runner()
    {
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
        var runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.hostingMode = PurrHostingMode.ProjectDefault; // The project's, which the build carries
        runner.projectKey = Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT");
        Build(scene, Room);
    }

    internal static void Build(UnityEngine.SceneManagement.Scene scene, string path)
    {
        if (!EditorSceneManager.SaveScene(scene, path)) throw new IOException(path);
        var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions
        {
            scenes = new[] { path },
            locationPathName = Environment.GetEnvironmentVariable("PURR_ROOMS_PLAYER"),
            target = EditorUserBuildSettings.activeBuildTarget,
            targetGroup = BuildPipeline.GetBuildTargetGroup(EditorUserBuildSettings.activeBuildTarget),
        });
        if (report.summary.result != BuildResult.Succeeded) throw new BuildFailedException("Player build failed.");
    }
}
