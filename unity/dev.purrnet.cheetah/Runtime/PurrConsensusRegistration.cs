#if UNITY_EDITOR
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
#if PURR_PURRNET
using PurrNet;
using PurrNet.Transports;
using PurrNet.Utils;
#endif
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // Who this editor registers simulations for Consensus as, and where. The registration itself is purr's (purr
    // register), which every engine's editor runs. Editor only. Never take the destination of a member's credential
    // from PurrTransport, an admission response, a redirect or a player setting.
    internal sealed class PurrConsensusRegistration
    {
        internal const string PublisherVariable = "PURR_CONSENSUS_PUBLISHER_TOKEN";
        const string Website = "https://purrnet.dev";
        const string SignIn = "Sign in to PurrNet under Project Settings > PurrNet Cheetah as a member of this project and try again.";
        const string Setup = "Link a PurrNet project under Project Settings > PurrNet Cheetah, or for a PurrTransport under Tools > PurrNet > PurrServices. Its public key starts with pk_pub_.";
        const string Players = "Consensus takes 2 to 64 players. Set Max players in Project Settings > PurrNet Cheetah > Match (or maxPlayers in [assembly: Settings]) to a number from 2 to 64 and build the game again.";
        const string ReplayUnavailable = "Could not read replay status. Check the project and the connection to purrnet.dev, then refresh.";
        readonly string site;
        readonly string[] sessions; // What signs this editor in, each tried after the one before is refused
        readonly string project;
        readonly bool publishes; // As the project's CI publisher, whose token purr takes out of the environment
        readonly string purr, noPurr, folder;
        // A custom PurrServices URL may register metadata. Only the canonical HTTPS website, one the environment names
        // for every engine's editor and the disposable loopback test may receive a build.
        internal readonly bool canUpload;

        // The purr of this project, or why it has none (Editor/PurrSettings.cs)
        internal static Func<(string purr, string why)> FindPurr;

        PurrConsensusRegistration(string site, string[] sessions, string project, bool publishes, bool canUpload)
        {
            this.site = site;
            this.sessions = sessions;
            this.project = project;
            this.publishes = publishes;
            this.canUpload = canUpload;
            (purr, noPurr) = FindPurr();
            folder = PurrLibrary.ProjectFolder;
        }

        static bool Key(string value, string prefix)
        {
            if (value == null || value.Length != prefix.Length + 64 || !value.StartsWith(prefix, StringComparison.Ordinal)) return false;
            for (int i = prefix.Length; i < value.Length; ++i)
                if (!(value[i] >= '0' && value[i] <= '9' || value[i] >= 'a' && value[i] <= 'f')) return false;
            return true;
        }

        internal static bool IsProject(string key) => Key(key, "pk_pub_");
        internal static bool IsAccount(string key) => Key(key, "pk_");

        // A batch test's run, whose website is its fixture on this machine. It never reads or writes the user's sign-in
        static string TrialProject => Application.isBatchMode ? Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT") : null;
        static bool TrialSite(out string origin)
        {
            var known = int.TryParse(Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_REGISTRY"), out int port) && port >= 1 && port <= 65535;
            origin = known ? "http://127.0.0.1:" + port : null;
            return known;
        }

        // The website whose API the environment names for every engine's editor and for purr (PURRNET_API), or null
        static string Named
        {
            get
            {
                var api = Environment.GetEnvironmentVariable("PURRNET_API")?.Trim().TrimEnd('/');
                if (string.IsNullOrEmpty(api)) return null;
                return api.EndsWith("/api", StringComparison.Ordinal) ? api.Substring(0, api.Length - 4) : api;
            }
        }

        // Where an account signs in and has its projects (Editor/PurrAccount.cs), or null for a test with no fixture
        internal static string Site => string.IsNullOrEmpty(TrialProject) ? Named ?? Website : TrialSite(out var origin) ? origin : null;

        // The account key purrnet.dev gives an editor that signs in, "" for none. PurrNet's own windows keep it in the
        // same place, so one sign-in is both's. It goes to purrnet.dev alone: another website's is kept by its name
        static string AccountPreference => "PurrNet_PackageManager_ApiKey" + (Named == null || Named == Website ? "" : ":" + Named);
        static string trialAccount;
        internal static string Account
        {
            get => string.IsNullOrEmpty(TrialProject) ? EditorPrefs.GetString(AccountPreference, "")
                : trialAccount ?? Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_SESSION") ?? "";
            set
            {
                if (!string.IsNullOrEmpty(TrialProject)) trialAccount = value;
                else if (value.Length == 0) EditorPrefs.DeleteKey(AccountPreference);
                else EditorPrefs.SetString(AccountPreference, value);
            }
        }

        // Whether this editor can register builds: signed in here or in one of PurrNet's windows
        internal static bool SignedIn => string.IsNullOrEmpty(TrialProject) ? Sessions(Origin).Length > 0 : Sessions(null).Length > 0;

        // PurrServices may name another website for its own sessions, which are kept by website
        static string Origin
        {
            get
            {
                if (Named != null) return Named;
#if PURR_PURRNET
                if (ApplicationConstants.TryGet("PurrServices.serverUrl", out var value) && !string.IsNullOrWhiteSpace(value)) return value.TrimEnd('/');
#endif
                return Website;
            }
        }

        // The sign-ins there are for a website, or a test's (null)
        static string[] Sessions(string origin)
        {
            var found = new List<string>();
            var session = origin == null ? null : EditorPrefs.GetString("PurrServices.editorSession:" + origin, null);
            if (Key(session, "pes_")) found.Add(session);
            var account = origin == null || origin == Site ? Account : null;
            if (IsAccount(account) || origin == null && Key(account, "pes_")) found.Add(account);
            return found.ToArray();
        }

#if PURR_PURRNET
        // The build profile is independent of the Editor's Play Mode link.
        // Older PurrNet installations have no hosting mode on the transport.
        internal static string BuildProject => ApplicationConstants.TryGet("PurrServices.build.apiKey", out var value)
            ? value?.Trim() : null;

        // Whether PurrNet carries the matches of a scene, and not a runner of its own
        internal static bool Networked(UnityEngine.SceneManagement.Scene scene)
        {
            if (!scene.IsValid() || !scene.isLoaded) return false;
            foreach (var root in scene.GetRootGameObjects())
                if (root.GetComponentInChildren<NetworkManager>(true) != null) return true;
            return false;
        }

        // Whether a NetworkManager's matches on `transport` are in Consensus rooms
        internal static bool Consensus(GenericTransport transport)
        {
            if (!(transport is PurrTransport)) return false;
            using var settings = new SerializedObject(transport);
            var mode = settings.FindProperty("_hostingMode");
            return mode != null && mode.enumValueIndex >= 0 && mode.enumNames[mode.enumValueIndex] == "Consensus";
        }

        internal static bool Hosted(GameObject root)
        {
            foreach (var transport in root.GetComponentsInChildren<PurrTransport>(true))
            {
                if (!Consensus(transport)) continue;
                using var settings = new SerializedObject(transport);
                // Older PurrNet packages route Consensus separately. Follow the
                // installed transport so a loopback build never registers by mistake.
                var legacy = settings.FindProperty("_consensusUrl");
                var url = legacy == null ? transport.masterServer : legacy.stringValue;
                if (Uri.TryCreate(url, UriKind.Absolute, out var address) && address.Scheme == "https") return true;
            }
            return false;
        }
#endif

        // Called on Unity's main thread. The private batch fixture uses only
        // its own one-run credentials and never reads the user's EditorPrefs.
        internal static PurrConsensusRegistration Capture(string project, bool trial = false)
            => CaptureSession(project, trial, null, out _);

        // Only a batch player build may select a CI publisher. Its secret is
        // independent of the Editor session used for Play and the Inspector.
        internal static PurrConsensusRegistration CapturePlayer(string project, out string error)
            => CaptureSession(project, false, Application.isBatchMode ? Environment.GetEnvironmentVariable(PublisherVariable) : null,
                out error);

        static PurrConsensusRegistration CaptureSession(string project, bool trial, string publisher, out string error)
        {
            error = Setup;
            if (!Key(project, "pk_pub_")) return null;
            var publishes = !string.IsNullOrEmpty(publisher);
            var testProject = TrialProject;
            if (trial || !string.IsNullOrEmpty(testProject))
            {
                if (project != testProject || !TrialSite(out var fixture)) return null;
                // Never route an inherited publisher secret to a fixture.
                if (publishes)
                {
                    using var sha = SHA256.Create();
                    var id = BitConverter.ToString(sha.ComputeHash(Encoding.ASCII.GetBytes(publisher))).Replace("-", "").ToLowerInvariant();
                    error = PublisherVariable + " isn't the one this test made.";
                    if (id != Environment.GetEnvironmentVariable("PURR_CONSENSUS_TEST_PUBLISHER_SHA256")) return null;
                }
                error = null;
                return new PurrConsensusRegistration(fixture, publishes ? null : Sessions(null), project, publishes, true);
            }

            var origin = Origin;
            var custom = Named == null && origin != Website;
            if (publishes && custom)
            {
                error = "CI publisher credentials require the PurrServices website https://purrnet.dev.";
                return null;
            }
            // purr says what is wrong with one the environment names
            if (custom && (!Uri.TryCreate(origin, UriKind.Absolute, out var url) || url.Scheme != "https" ||
                !url.IsWellFormedOriginalString() || url.UserInfo.Length != 0 || url.AbsolutePath != "/" ||
                url.Query.Length != 0 || url.Fragment.Length != 0)) return null;
            error = null;
            return new PurrConsensusRegistration(origin, publishes ? null : Sessions(origin), project, publishes, !custom);
        }

        static HttpClient Client(string session)
        {
            var client = new HttpClient(new HttpClientHandler
            {
                AllowAutoRedirect = false, UseCookies = false, UseProxy = false, MaxResponseHeadersLength = 8
            }) { MaxResponseContentBufferSize = 4096, Timeout = TimeSpan.FromSeconds(15) };
            client.DefaultRequestHeaders.Authorization = new AuthenticationHeaderValue("Bearer", session);
            client.DefaultRequestHeaders.UserAgent.ParseAdd("PurrNetCheetah/1");
            return client;
        }

        [Serializable]
        sealed class Replay
        {
            public string projectId = null;
            public bool independentReplay;
            public bool uploadsAvailable;
        }

        // Whether another of this editor's sign-ins may still be a member: the last one's answer is said
        bool Another(HttpStatusCode refused, int tried) =>
            (refused == HttpStatusCode.Unauthorized || refused == HttpStatusCode.Forbidden) && tried + 1 < sessions.Length;

        // Read by the optional PurrTransport Inspector only. The status
        // never authorizes an upload or affects registration or room admission.
        internal static async Task<(bool? enabled, string url, string message)> ReadReplay(string project)
        {
            var editor = Capture(project);
            if (editor == null) return (null, null, Setup);
            if (editor.sessions.Length == 0) return (null, null, SignIn);
            if (!Uri.TryCreate(editor.site, UriKind.Absolute, out var site) || site.Scheme != "https" && !site.IsLoopback) return (null, null, ReplayUnavailable);
            try
            {
                for (int i = 0; ; ++i)
                {
                    using var client = Client(editor.sessions[i]);
                    client.DefaultRequestHeaders.Add("project_key", project);
                    using var response = await client.GetAsync(new Uri(site, "/api/editor/consensus/replay")).ConfigureAwait(false);
                    if (editor.Another(response.StatusCode, i)) continue;
                    if (response.StatusCode != HttpStatusCode.OK)
                        return (null, null, (int)response.StatusCode switch
                        {
                            401 => SignIn,
                            403 => "Check project membership, the linked project key and relay access, then refresh.",
                            429 => "Wait a minute before refreshing replay settings.",
                            _ => ReplayUnavailable
                        });
                    var bytes = await response.Content.ReadAsByteArrayAsync().ConfigureAwait(false);
                    var json = new UTF8Encoding(false, true).GetString(bytes);
                    // Missing fields must not be presented as a project opting out.
                    var policy = JsonUtility.FromJson<Replay>(json);
                    var check = new Replay { independentReplay = true, uploadsAvailable = true };
                    JsonUtility.FromJsonOverwrite(json, check);
                    if (policy == null || policy.independentReplay != check.independentReplay || policy.uploadsAvailable != check.uploadsAvailable ||
                        string.IsNullOrEmpty(policy.projectId) || policy.projectId.Length > 128)
                        return (null, null, ReplayUnavailable);
                    foreach (char c in policy.projectId)
                        if (!(c >= '0' && c <= '9' || c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c == '-' || c == '_'))
                            return (null, null, ReplayUnavailable);
                    var url = new Uri(site, "/dashboard/" + policy.projectId + "/relay#independent-replay");
                    if (!policy.independentReplay)
                        return (false, url.AbsoluteUri, "Replay storage is suspended for this project. Only build metadata is registered. Hosted rooms can still open.");
                    const string description = "Hosted Consensus stores private match inputs for replay. ";
                    return (true, url.AbsoluteUri, description + (policy.uploadsAvailable
                        ? "Player builds upload the simulation, its assets and its code, whatever platform they are for. Play Mode registers metadata only. Rooms can start while the build is being prepared. Results remain unverified."
                        : "Private build uploads are unavailable for this account or project. Only build metadata is registered."));
                }
            }
            catch (Exception) { return (null, null, ReplayUnavailable); }
        }

        // Registers what `what` names, as `purr register` takes it: purr's word for why purrnet.dev doesn't have it and what
        // to do, or a null word once it does, and what purr warns of, null for nothing.
        internal async Task<(string word, string why)> Register(string what, CancellationToken token = default)
        {
            if (purr == null) return ("purr", noPurr);
            var words = $"register {what} --project {project}";
            if (publishes) return await Task.Run(() => Ask(words, null, token)).ConfigureAwait(false);
            (string word, string why) said = default;
            foreach (var session in sessions.DefaultIfEmpty("")) // With none, purr says so, after what else is wrong
            {
                said = await Task.Run(() => Ask(words + " --token-stdin", session, token)).ConfigureAwait(false);
                if (said.word is not ("sign-in" or "access")) break; // Another of this editor's sign-ins may be a member
            }
            return said;
        }

        // The match the editor plays, for no system and with no file to watch it by. Null, or why it isn't registered.
        internal static async Task<string> RegisterMatch(PurrConsensusRegistration editor, string build, uint players, CancellationToken token)
        {
            if (editor == null) return Setup;
            var (word, why) = await editor.Register($"{build} --players {players}", token).ConfigureAwait(false);
            return word == null ? null : why;
        }

        // A line of what purr says (--messages json), as far as it's read here
        [Serializable]
        sealed class Said
        {
#pragma warning disable 0649 // Set by JsonUtility
            public string severity, code, text;
            public string[] notes;
#pragma warning restore 0649

            public string Words => string.Join("\n", new[] { text }.Concat(notes ?? Array.Empty<string>()));
        }

        // One purr, which is handed the sign-in on its input, where no other program of the machine reads it. A CI
        // publisher's token purr takes out of its environment itself.
        (string word, string why) Ask(string words, string session, CancellationToken token)
        {
            var start = new ProcessStartInfo
            {
                FileName = purr, Arguments = words + " --messages json", WorkingDirectory = folder, UseShellExecute = false, CreateNoWindow = true,
                RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true,
                StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8,
            };
            start.EnvironmentVariables["PURRNET_API"] = site + "/api";
            if (session != null) start.EnvironmentVariables.Remove(PublisherVariable);
            using var process = new Process { StartInfo = start };
            try
            {
                PurrProcesses.Begin(process);
            }
            catch (Exception e)
            {
                return ("purr", $"Couldn't start {purr}: {e.Message}");
            }
            using var ends = token.Register(() =>
            {
                try { process.Kill(); }
                catch (Exception) { } // It ended meanwhile
            });
            using (var input = process.StandardInput.BaseStream) // Its writer may begin with a byte order mark
            {
                var bytes = Encoding.ASCII.GetBytes((session ?? "") + "\n");
                try { input.Write(bytes, 0, bytes.Length); }
                catch (System.IO.IOException) { } // purr ended without reading it, and says why
            }
            var answer = process.StandardOutput.ReadToEndAsync();
            var lines = process.StandardError.ReadToEnd().Trim();
            process.WaitForExit();
            token.ThrowIfCancellationRequested();
            var messages = lines.Split('\n').Where(line => line.StartsWith("{\"event\":\"message\"", StringComparison.Ordinal))
                .Select(JsonUtility.FromJson<Said>).ToArray();
            if (process.ExitCode == 0)
            {
                var warnings = messages.Where(said => said.severity == "warning").Select(said => said.Words).ToArray();
                return (null, warnings.Length == 0 ? null : string.Join("\n", warnings));
            }
            var refusal = messages.FirstOrDefault(said => said.severity == "error" && !string.IsNullOrEmpty(said.code));
            if (refusal != null)
                return (refusal.code, refusal.code switch { "sign-in" => SignIn, "project" => Setup, "players" => Players, _ => refusal.Words });
            return ("purr", $"purr register ended with {process.ExitCode}:\n{lines}{answer.Result.Trim()}");
        }
    }
}
#endif
