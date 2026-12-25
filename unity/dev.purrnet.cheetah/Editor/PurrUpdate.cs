using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Text.RegularExpressions;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.PackageManager;
using UnityEditor.PackageManager.Requests;
using Debug = UnityEngine.Debug;
using PackageInfo = UnityEditor.PackageManager.PackageInfo;

namespace PurrNet.Cheetah.Editor
{
    // Whether a newer release of this package is out, which the toolbar has an Update button for (PurrToolbar), and
    // the update itself. The releases are the tags of the git repository the project installs the package from, asked
    // of the machine's own git as the Package Manager does, so whoever could install it can be told. A released package
    // put in the project by hand is told of one too, with no button: it can't be replaced for its user, as a folder in
    // Packages goes before what the Package Manager installs. A checkout, a branch or a commit was chosen, and is told
    // nothing.
    static class PurrUpdate
    {
        const string Releases = "https://github.com/PurrNet/Cheetah-Unity.git"; // For a package from no repository
        const string Found = "PurrNet.Cheetah.UpdateFound";
        const double Again = 4 * 60 * 60; // Seconds: an editor may stay open for days
        const double Longest = 30; // Seconds git may take
        const double Settled = 2; // Seconds after an update with nothing to compile

        static readonly Regex release = new Regex(@"^v?(\d+\.\d+\.\d+)$");
        static readonly List<string> tags = new List<string>();
        static string url, current;
        static string Checked => "PurrNet.Cheetah.UpdateChecked." + current; // Another version is looked for at once
        static Process git;
        static double started;
        static bool ended; // git's output did, under the lock of `tags`

        /// <summary>The newest release where it is newer than the installed package, or null.</summary>
        internal static string Newer { get; private set; }

        /// <summary>The installed package's version.</summary>
        internal static string Current => current;

        /// <summary>Whether the update can be installed from here: the project has the package from git.</summary>
        internal static bool Installs { get; private set; }

        /// <summary>Whether the update was asked for and isn't loaded yet. No build of the game begins meanwhile.</summary>
        internal static bool Updating { get; private set; }

        [InitializeOnLoadMethod]
        static void Watch()
        {
            if (!UnityEngine.Application.isBatchMode && !PurrSettings.OnlyReads) Begin();
        }

        internal static void Begin()
        {
            var package = PackageInfo.FindForAssembly(typeof(PurrUpdate).Assembly);
            if (package == null) return;
            current = package.version;
            Installs = package.source == PackageSource.Git;
            url = Installs ? package.packageId.Substring(package.packageId.IndexOf('@') + 1) : Releases;
            if (Installs ? To(url, current) == null : PurrToolchain.Version == null) return;
            Newer = Newest(new[] { SessionState.GetString(Found, "") }, current);
            EditorApplication.update += Look;
            AssemblyReloadEvents.beforeAssemblyReload += () =>
            {
                if (git == null) return;
                SessionState.EraseFloat(Checked); // Asked again after the reload
                Stop();
            };
        }

        static void Look()
        {
            var now = EditorApplication.timeSinceStartup;
            if (git != null)
            {
                bool done;
                lock (tags) done = ended && git.HasExited;
                if (!done && now - started < Longest) return;
                // With no network, or no git, nothing is said: it is asked again later
                if (done && git.ExitCode == 0)
                {
                    lock (tags) Newer = Newest(tags, current);
                    SessionState.SetString(Found, Newer ?? "");
                }
                Stop();
                return;
            }
            if (EditorApplication.isPlayingOrWillChangePlaymode || EditorApplication.isCompiling) return;
            var last = SessionState.GetFloat(Checked, -1);
            if (last >= 0 && now - last < Again) return;
            SessionState.SetFloat(Checked, (float)now);
            started = now;
            Ask(Remote(url));
        }

        static void Ask(string remote)
        {
            lock (tags)
            {
                tags.Clear();
                ended = false;
            }
            var start = new ProcessStartInfo
            {
                FileName = "git",
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardInput = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
            };
            foreach (var argument in new[] { "ls-remote", "--tags", "--refs", "--", remote, "v*" }) start.ArgumentList.Add(argument);
            // Never a question to its user: one who isn't signed in is told nothing
            start.Environment["GIT_TERMINAL_PROMPT"] = "0";
            start.Environment["GCM_INTERACTIVE"] = "never";
            if (!start.Environment.ContainsKey("GIT_SSH_COMMAND")) start.Environment["GIT_SSH_COMMAND"] = "ssh -o BatchMode=yes";
            var asked = new Process { StartInfo = start };
            asked.OutputDataReceived += (_, line) =>
            {
                lock (tags)
                {
                    if (git != asked) return;
                    if (line.Data == null) ended = true;
                    else tags.Add(line.Data.Substring(line.Data.LastIndexOf('/') + 1));
                }
            };
            asked.ErrorDataReceived += (_, _) => { };
            try
            {
                lock (tags) git = asked;
                PurrProcesses.Begin(asked);
                asked.StandardInput.Close();
                asked.BeginOutputReadLine();
                asked.BeginErrorReadLine();
            }
            catch (Exception)
            {
                lock (tags) git = null;
                asked.Dispose();
            }
        }

        static void Stop()
        {
            Process asked;
            lock (tags)
            {
                asked = git;
                git = null;
            }
            try
            {
                if (!asked.HasExited) asked.Kill();
            }
            catch (Exception)
            {
                // It ended by itself meanwhile
            }
            asked.Dispose();
        }

        /// <summary>The newest of a repository's tags where it is a release newer than `current`, or null.</summary>
        internal static string Newest(IEnumerable<string> tags, string current)
        {
            if (!Version.TryParse(current, out var newest)) return null;
            string found = null;
            foreach (var tag in tags)
            {
                var match = release.Match(tag);
                if (!match.Success || !Version.TryParse(match.Groups[1].Value, out var version) || version <= newest) continue;
                newest = version;
                found = match.Groups[1].Value;
            }
            return found;
        }

        /// <summary>
        /// What the project installs for `version`: the same URL, which the Package Manager fetches again, or the
        /// version's tag where it is pinned to one. Null for a URL at a branch or a commit.
        /// </summary>
        internal static string To(string url, string version)
        {
            var at = url.IndexOf('#');
            if (at < 0) return url;
            return release.IsMatch(url.Substring(at + 1)) ? url.Substring(0, at) + "#v" + version : null;
        }

        /// <summary>The repository as git names it: without the Package Manager's own additions.</summary>
        internal static string Remote(string url)
        {
            var end = url.IndexOfAny(new[] { '?', '#' });
            if (end >= 0) url = url.Substring(0, end);
            return url.StartsWith("git+", StringComparison.Ordinal) ? url.Substring(4) : url;
        }

        internal static void Press()
        {
            if (Newer == null || !Installs || Updating) return;
            if (EditorUtility.DisplayDialog("Update PurrNet Cheetah", $"Update from {current} to {Newer}?", "Update", "Not Now")) Update();
        }

        internal static void Update()
        {
            Updating = true;
            AddRequest adding = null;
            var idle = double.MaxValue; // Since when Unity has nothing left to import or compile of it
            EditorApplication.update += Wait;

            void Wait()
            {
                if (adding == null)
                {
                    // A build reads the package's folder, which the Package Manager takes away
                    if (!PurrBuild.Building) adding = Client.Add(To(url, Newer));
                    return;
                }
                if (!adding.IsCompleted) return;
                var now = EditorApplication.timeSinceStartup;
                if (adding.Status == StatusCode.Failure) Debug.LogError($"PurrNet Cheetah wasn't updated to {Newer}: {adding.Error?.message} Try again, or set its version in Packages/manifest.json.");
                else
                {
                    if (EditorApplication.isCompiling || EditorApplication.isUpdating) idle = double.MaxValue;
                    else if (idle == double.MaxValue) idle = now;
                    if (now - idle < Settled) return;
                    // Compiling it loads the new version. One whose scripts are the same is compiled by nothing, and
                    // the editor would go on with the purr of the version before it
                    if (!EditorUtility.scriptCompilationFailed) EditorUtility.RequestScriptReload();
                    Newer = null;
                }
                Updating = false;
                EditorApplication.update -= Wait;
            }
        }
    }
}
