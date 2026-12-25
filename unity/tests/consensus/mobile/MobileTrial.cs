#if PURR_MOBILE_TRIAL
using System;
using System.IO;
using System.Text.RegularExpressions;
using PurrNet.Transports;
using UnityEngine;

// Each device consumes its own short-lived script. Neither the APK nor
// the Xcode project contains credentials, a room or a balancer override.
[Serializable]
public sealed class MobileTrial
{
    public string room, role, region, key, initial, rejoin;
    public bool externalDrop;
    public long expires;
    [NonSerialized] public string directory, port;
    double waitUntil;
    string barrier;

    public static MobileTrial Open()
    {
#if PURR_CONSENSUS_PLAYER_TRIAL && UNITY_STANDALONE_WIN
        string root = Environment.GetEnvironmentVariable("PURR_TRIAL_DIRECTORY");
#elif UNITY_ANDROID || UNITY_IOS
        string root = Application.persistentDataPath;
#else
        throw new InvalidOperationException("Use an Android or iOS player or the Windows loopback rehearsal.");
#endif
#if (PURR_CONSENSUS_PLAYER_TRIAL && UNITY_STANDALONE_WIN) || UNITY_ANDROID || UNITY_IOS
        var file = Path.Combine(root, "mobile.json");
        var trial = JsonUtility.FromJson<MobileTrial>(File.ReadAllText(file));
        long now = DateTimeOffset.UtcNow.ToUnixTimeSeconds();
        if (trial == null || !Regex.IsMatch(trial.room ?? "", @"\Amobile-[a-f0-9]{24}\z") ||
            (trial.role != "creator" && trial.role != "guest") ||
            (trial.externalDrop && trial.role != "guest") ||
            !Link(trial.initial) || !Link(trial.rejoin) ||
            !Regex.IsMatch(trial.region ?? "", @"\A[a-z-]{2,20}\z") ||
            trial.expires < now || trial.expires > now + 1200)
            throw new InvalidDataException("Use a fresh device trial script.");
#if PURR_CONSENSUS_PLAYER_TRIAL
        trial.port = Environment.GetEnvironmentVariable("PURR_TRIAL_PORT");
        if (!string.IsNullOrEmpty(trial.key) || trial.externalDrop)
            throw new InvalidDataException("Rehearse on loopback only.");
#else
        if (!Regex.IsMatch(trial.key ?? "", @"\Apk_pub_[a-f0-9]{64}\z"))
            throw new InvalidDataException("Expected a disposable public project key.");
#endif
        trial.directory = Path.Combine(root, trial.room);
        if (Directory.Exists(trial.directory)) throw new InvalidDataException("Use a fresh trial room.");
        Directory.CreateDirectory(trial.directory);
        File.Delete(file);
        File.WriteAllText(Path.Combine(trial.directory, "platform"), Application.platform.ToString());
        return trial;
#endif
    }

    static bool Link(string name) => name == "UDP" || name == "WebSocket";

    public PurrTransport.ConnectionProtocol CheckLink(int attempt, PurrTransport.ConnectionProtocol actual)
    {
        File.WriteAllText(Path.Combine(directory, "link-" + attempt), actual.ToString());
        return (attempt == 1 ? initial : rejoin) == "UDP"
            ? PurrTransport.ConnectionProtocol.UDP : PurrTransport.ConnectionProtocol.WebSocket;
    }

    // The operator starts the guest after the creator writes "join".
    // The shared Round already checked the other player's command before
    // these barriers. Wait for the peer to play alone for at least 128
    // ticks, and for the returning creator to observe 30 more ticks.
    // Both peers independently check these tick counts and the final world.
    public bool Seen(string name)
    {
        if (name == "abort") return false;
        if (name == "guest-ready" || name == "join" || name == "guest-shared") return true;
        bool resumed = name == "creator-resumed";
        if (!resumed && name != "resume-" + role) throw new InvalidOperationException(name);
        if (barrier != name)
        {
            barrier = name;
            waitUntil = Time.realtimeSinceStartupAsDouble + (resumed ? 1 : 3.5);
            if (!resumed) File.WriteAllText(Path.Combine(directory, "disconnected"), "");
        }
        return Time.realtimeSinceStartupAsDouble >= waitUntil;
    }
}
#endif
