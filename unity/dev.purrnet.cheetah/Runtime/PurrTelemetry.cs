using System;
using System.Text;
using UnityEngine;
#if PURR_UNITY_WEB_REQUEST
using UnityEngine.Networking;
#endif

namespace PurrNet.Cheetah.Unity
{
    // Anonymous usage counts, as PurrNet Lion sends them (docs/pages/telemetry.md says what, and how to turn it off): one
    // as a project is opened in the editor (Editor/PurrTelemetryEditor.cs), and one as this machine opens a room or is in a match with others.
    // The website keeps them apart from Lion's by their names and by cheetah_version.
    internal static class PurrTelemetry
    {
        internal static string Endpoint = "https://purrnet.dev/api/telemetry/event"; // (Set by a test too)
        const string InstallKey = "PurrNet_InstallId"; // Lion's: a machine with both is one installation

        [Serializable]
        internal sealed class Event
        {
            public string installation_id;
            public string event_type;
            public string source;
            public string project_id; // "" for none, which the website takes as not sent
        }

        [Serializable]
        sealed class Started
        {
            public string cheetah_version, unity_version, os;
        }

        [Serializable]
        sealed class Connection
        {
            public string cheetah_version, transport;
            public int player_count;
        }

        // What the editor says of the project: whether it sends, the package's version and the project's id. A player's
        // build has them in its PurrBuilt
        internal static Func<(bool on, string version, string project)> FindProject;

        // Hands the JSON on. A test's: keeps it
        internal static Action<string> Send = Post;

        // Whether this process may send at all, whatever the project says. A test's: true
        internal static Func<bool> Allowed = () => MaySend(Application.isBatchMode, Environment.GetEnvironmentVariable("CI"));

        internal static bool MaySend(bool batch, string ci)
        {
#if PURRNET_NO_TELEMETRY || (UNITY_WEBGL && !UNITY_EDITOR)
            // Off for the whole project, or a page: purrnet.dev takes these from no other site's
            return false;
#else
            return !batch && !string.Equals(ci, "true", StringComparison.OrdinalIgnoreCase);
#endif
        }

        internal static void SendStarted() => Say("cheetah_project_start", version => new Started
        {
            cheetah_version = version, unity_version = Application.unityVersion, os = SystemInfo.operatingSystem,
        });

        internal static void SendConnection(string transport, int players) => Say("cheetah_connection", version => new Connection
        {
            cheetah_version = version, transport = transport, player_count = players,
        });

        /// <summary>What carries a match, or null for one with no room and nobody else in it, which isn't counted.</summary>
        internal static string TransportOf(IPurrNetwork network, uint consensus, bool server, int players, string room)
        {
            if (players < 1) return null; // One just left, whose room is told as gone
            if (consensus == 2 || network is IConsensusNetwork) return "Consensus";
            if (server && players < 2 && room.Length == 0) return null;
            if (network != null) return network is IPurrNetworkSaysLost ? "PurrNet" : "Custom";
            // A dedicated server's match has its address and number for a code ("play.example.com:5001/1")
            return room.Length > 0 && room.IndexOf('/') < 0 ? "PurrLay" : "Direct";
        }

        static void Say(string type, Func<string, object> metadata)
        {
            try
            {
                if (!Allowed()) return;
                var (on, version, project) = FindProject != null ? FindProject() : (PurrBuilt.Telemetry, PurrBuilt.Version, PurrBuilt.TelemetryProject);
                if (!on) return;
                var json = JsonUtility.ToJson(new Event
                {
                    installation_id = Installation(), event_type = type, source = Application.isEditor ? "editor" : "build", project_id = project ?? "",
                });
                // JsonUtility writes no field of type object, so the metadata is put in by hand
                Send(json.Substring(0, json.Length - 1) + ",\"metadata\":" + JsonUtility.ToJson(metadata(version ?? "")) + "}");
            }
            catch (Exception)
            {
                // A game never hears of its telemetry failing
            }
        }

        static string Installation()
        {
            var id = PlayerPrefs.GetString(InstallKey, "");
            if (id.Length > 0) return id;
            id = Guid.NewGuid().ToString();
            PlayerPrefs.SetString(InstallKey, id);
            PlayerPrefs.Save();
            return id;
        }

        static void Post(string json)
        {
#if PURR_UNITY_WEB_REQUEST
            var request = new UnityWebRequest(Endpoint, UnityWebRequest.kHttpVerbPOST)
            {
                uploadHandler = new UploadHandlerRaw(Encoding.UTF8.GetBytes(json)) { contentType = "application/json" }, timeout = 10,
            };
            request.SendWebRequest().completed += _ => request.Dispose();
#endif
        }
    }
}
