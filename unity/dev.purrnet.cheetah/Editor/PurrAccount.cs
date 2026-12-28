// Signing in to purrnet.dev and linking the PurrNet project a game's Consensus rooms belong to, with nothing of
// PurrNet's installed: the account registers the game's builds (Runtime/PurrConsensusRegistration.cs), and the link is
// PurrProjectSettings.projectKey. Shown by the runner's Inspector and Project Settings (PurrHostingGUI).

using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditorInternal;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    internal static class PurrAccount
    {
        const int SignInSeconds = 300;

        [Serializable]
        internal sealed class Project
        {
            public string id = null;
            public string name = null;
            public string publicKey = null;
            public string role = null; // "member" for another account's project this one is in
        }

        // A sign-in waiting for the browser
        sealed class Waiting
        {
            public HttpListener listener;
            public Action then; // What the sign-in was for, once signed in: a new project linked, or the account's listed
        }

        static Waiting waiting;
        static bool asking; // purrnet.dev

        // Opens the sign-in's page. A test answers the page itself
        internal static Action<string> open = Application.OpenURL;

        internal static bool SignedIn => PurrConsensusRegistration.SignedIn;
        // The key this window signs in with, which lists and makes projects. PurrServices' own session doesn't
        internal static bool HasAccount => PurrConsensusRegistration.IsAccount(PurrConsensusRegistration.Account);

        /// <summary>What it's doing now, null when nothing.</summary>
        internal static string Busy => waiting != null ? "Waiting for sign-in..." : asking ? "Asking purrnet.dev..." : null;
        internal static bool WaitsForBrowser => waiting != null;
        /// <summary>Why the last thing asked of it didn't happen, null when it did.</summary>
        internal static string Problem { get; private set; }
        /// <summary>The account's projects once asked for, for the one to link to be picked from.</summary>
        internal static List<Project> Projects { get; private set; }

        internal static string LinkLabel => HasAccount ? "Link Free Project" : "Sign In & Link Free Project";

        [InitializeOnLoadMethod]
        static void Hook()
        {
            // A reload would leave the port open with nobody to read the answer
            AssemblyReloadEvents.beforeAssemblyReload += Cancel;
        }

        static void Changed(string problem = null)
        {
            Problem = problem;
            InternalEditorUtility.RepaintAllViews();
        }

        /// <summary>Opens purrnet.dev in the browser, which hands this editor the account's key.</summary>
        internal static void SignIn(Action then = null)
        {
            Cancel();
            var site = PurrConsensusRegistration.Site;
            if (site == null) return;
            var port = FreePort();
            var now = new Waiting { listener = new HttpListener(), then = then };
            now.listener.Prefixes.Add($"http://localhost:{port}/");
            try
            {
                now.listener.Start();
            }
            catch (Exception e) when (e is HttpListenerException || e is System.Net.Sockets.SocketException)
            {
                Changed($"Couldn't listen on localhost:{port} for the sign-in ({e.Message}). Try again, and check that no firewall blocks the Unity Editor.");
                return;
            }
            waiting = now;
            var main = SynchronizationContext.Current;
            new Thread(() => Listen(now, site, main)) { IsBackground = true, Name = "PurrNet sign-in" }.Start();
            _ = GiveUp(now);
            open($"{site}/auth/unity?port={port}");
            Changed();
        }

        static async Task GiveUp(Waiting now)
        {
            await Task.Delay(TimeSpan.FromSeconds(SignInSeconds));
            if (waiting != now) return;
            Cancel();
            Changed($"The browser didn't finish the sign-in in {SignInSeconds / 60} minutes. Press Sign In again.");
        }

        internal static void Cancel()
        {
            var now = waiting;
            waiting = null;
            if (now == null) return;
            now.listener.Close();
            Changed();
        }

        internal static void SignOut()
        {
            Cancel();
            PurrConsensusRegistration.Account = "";
            Projects = null;
            Changed();
        }

        static int FreePort()
        {
            var probe = new System.Net.Sockets.TcpListener(IPAddress.Loopback, 0);
            probe.Start();
            var port = ((IPEndPoint)probe.LocalEndpoint).Port;
            probe.Stop();
            return port;
        }

        // Its own thread, until the page has sent a key or the listener is closed
        static void Listen(Waiting now, string site, SynchronizationContext main)
        {
            string key = null;
            while (key == null)
            {
                HttpListenerContext context;
                try
                {
                    context = now.listener.GetContext();
                }
                catch (Exception e) when (e is HttpListenerException || e is ObjectDisposedException || e is InvalidOperationException)
                {
                    return; // Closed
                }
                try
                {
                    key = Answer(context, site);
                }
                catch (Exception e) when (e is IOException || e is HttpListenerException || e is ObjectDisposedException)
                {
                    // The page went away before its answer: it can ask again
                }
            }
            main.Post(_ => Finish(now, key), null);
        }

        // The page's request: its preflight, or GET /?key=. Only purrnet.dev's own page may sign this editor in, or any
        // open tab could link the project to an account that isn't the developer's
        static string Answer(HttpListenerContext context, string site)
        {
            var from = context.Request.Headers["Origin"];
            var key = from == site ? context.Request.QueryString["key"] : null;
            var answer = context.Response;
            var said = "";
            if (from != site) answer.StatusCode = 403;
            else
            {
                answer.AddHeader("Access-Control-Allow-Origin", site);
                answer.AddHeader("Access-Control-Allow-Methods", "GET, OPTIONS");
                answer.AddHeader("Access-Control-Allow-Private-Network", "true"); // A public page asks for one on this machine
                if (context.Request.HttpMethod == "OPTIONS")
                {
                    answer.StatusCode = 204;
                    key = null;
                }
                else if (PurrConsensusRegistration.IsAccount(key)) said = "ok";
                else
                {
                    answer.StatusCode = 400;
                    said = "missing key";
                    key = null;
                }
            }
            if (said.Length > 0)
            {
                var bytes = Encoding.UTF8.GetBytes(said);
                answer.ContentType = "text/plain";
                answer.ContentLength64 = bytes.Length;
                answer.OutputStream.Write(bytes, 0, bytes.Length);
            }
            answer.OutputStream.Close();
            return key;
        }

        static void Finish(Waiting now, string key)
        {
            if (waiting != now) return;
            waiting = null;
            now.listener.Close();
            PurrConsensusRegistration.Account = key;
            Projects = null;
            Changed();
            now.then?.Invoke();
        }

        /// <summary>Makes a free project named after the game and links it, signing in first where needed.</summary>
        internal static void Link()
        {
            if (Busy != null) return;
            if (HasAccount) _ = Make();
            else SignIn(Link);
        }

        [Serializable]
        sealed class Asked
        {
            public string name;
        }

        [Serializable]
        sealed class Made
        {
            public Project project = null;
        }

        internal static async Task Make(string name = null)
        {
            if (string.IsNullOrWhiteSpace(name)) name = string.IsNullOrWhiteSpace(Application.productName) ? Path.GetFileName(PurrSettings.ProjectFolder) : Application.productName;
            var made = await Ask<Made>(HttpMethod.Post, "/api/projects", JsonUtility.ToJson(new Asked { name = name }));
            if (made != null) Use(made.project);
        }

        [Serializable]
        sealed class Listed
        {
            public Project[] projects = null;
        }

        /// <summary>Asks for the account's projects, its own and those it's a member of, signing in first where needed.</summary>
        internal static async void List()
        {
            if (Busy != null) return;
            if (!HasAccount)
            {
                SignIn(List);
                return;
            }
            var listed = await Ask<Listed>(HttpMethod.Get, "/api/projects?shared=1", null);
            if (listed == null) return;
            var projects = new List<Project>();
            foreach (var project in listed.projects ?? Array.Empty<Project>())
                if (project != null && PurrConsensusRegistration.IsProject(project.publicKey)) projects.Add(project);
            Projects = projects.Count > 0 ? projects : null;
            Changed(projects.Count > 0 ? null : "This account has no PurrNet project yet. Press Link Free Project to make one.");
        }

        internal static void Use(Project project)
        {
            if (project == null || !PurrConsensusRegistration.IsProject(project.publicKey))
            {
                Changed("purrnet.dev answered without the project's public key. Copy it from the project's page there into PurrLay project key in Project Settings > PurrNet Cheetah.");
                return;
            }
            var settings = PurrProjectSettings.instance;
            settings.projectKey = project.publicKey;
            settings.projectName = project.name ?? "";
            settings.Save();
            Projects = null;
            Changed();
        }

        /// <summary>Forgets the project here. It stays on purrnet.dev.</summary>
        internal static void Unlink()
        {
            var settings = PurrProjectSettings.instance;
            settings.projectKey = settings.projectName = "";
            settings.Save();
            Changed();
        }

        [Serializable]
        sealed class Refusal
        {
            public string error = null;
        }

        // What purrnet.dev answers this account, or null with Problem saying why not
        static async Task<T> Ask<T>(HttpMethod method, string path, string json) where T : class
        {
            var site = PurrConsensusRegistration.Site;
            asking = true;
            Changed();
            string problem;
            try
            {
                // No redirect may carry the account's key elsewhere
                using var client = new HttpClient(new HttpClientHandler { AllowAutoRedirect = false, UseCookies = false })
                {
                    MaxResponseContentBufferSize = 1 << 20, Timeout = TimeSpan.FromSeconds(15)
                };
                using var request = new HttpRequestMessage(method, site + path);
                request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", PurrConsensusRegistration.Account);
                request.Headers.UserAgent.ParseAdd("PurrNetCheetah/1");
                if (json != null) request.Content = new StringContent(json, Encoding.UTF8, "application/json");
                using var response = await client.SendAsync(request);
                var text = await response.Content.ReadAsStringAsync();
                if (response.IsSuccessStatusCode)
                {
                    asking = false;
                    var answer = JsonUtility.FromJson<T>(text);
                    Changed();
                    return answer;
                }
                problem = Refused((int)response.StatusCode, text);
            }
            catch (Exception e) when (e is HttpRequestException || e is OperationCanceledException || e is ArgumentException)
            {
                problem = "Couldn't reach purrnet.dev. Check the connection and try again.";
            }
            asking = false;
            Changed(problem);
            return null;
        }

        static string Refused(int status, string text)
        {
            if (status == 401)
            {
                PurrConsensusRegistration.Account = ""; // Revoked: a button that says it's signed in would only fail again
                return "The sign-in to purrnet.dev is no longer valid. Sign in again.";
            }
            if (status == 429) return "Too many requests to purrnet.dev. Wait a minute and try again.";
            string said = null;
            try
            {
                said = JsonUtility.FromJson<Refusal>(text)?.error;
            }
            catch (ArgumentException)
            {
            }
            return string.IsNullOrWhiteSpace(said) ? $"purrnet.dev answered HTTP {status}. Try again in a moment."
                : $"purrnet.dev refused: {(said.Length > 300 ? said.Substring(0, 300) : said)}";
        }
    }
}
