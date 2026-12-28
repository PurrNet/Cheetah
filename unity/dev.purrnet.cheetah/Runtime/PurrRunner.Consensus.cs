// Consensus rooms with no PurrNet network: the runner's Hosting Mode, handed to the embed, whose room client carries
// them on desktop and the web (platform/src/consensus.c). In the editor, the build a
// project doesn't know is registered here as its first room opens, with the account this editor is signed in to: for
// these and for a NetworkManager's rooms (Transports/PurrConsensusNetwork.cs).

using System;
using System.Collections.Generic;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrRunner
    {
        // What this runner's game starts with: its own, the player build's, or the project's settings
        internal static PurrHostingMode HostingOf(PurrHostingMode own)
        {
            if (own != PurrHostingMode.ProjectDefault) return own;
            var mode = PurrBuilt.HostingMode;
            if (mode == PurrHostingMode.ProjectDefault && FindHosting != null) mode = FindHosting().mode;
            return mode == PurrHostingMode.ProjectDefault ? PurrHostingMode.Consensus : mode;
        }

        /// <summary>
        /// Who runs this runner's matches: its own Hosting Mode, or the project's where it has none. Player Hosted where a
        /// PurrNet transport or a network of the game's own carries them.
        /// </summary>
        public PurrHostingMode hosting => networkNow != null ? PurrHostingMode.PlayerHosted : HostingOf(hostingMode);

        static bool testRelaySaid;

        [UnityEngine.RuntimeInitializeOnLoadMethod(UnityEngine.RuntimeInitializeLoadType.SubsystemRegistration)]
        static void TestRelayStartOver() => testRelaySaid = false;

        // A room with no project's key is for testing: a Player Hosted one is on PurrNet's shared test relay, and a Consensus
        // one opens in the editor and a temporary link's page alone. Said once a run. A runner with a relay of its own set isn't on
        // PurrNet's, and neither is a dedicated server's match, whose code is its address and number ("play.example.com:5001/1")
        void SayTestRelay()
        {
            if (testRelaySaid || statusNow.room[0] == 0 || room.IndexOf('/') >= 0 || statusNow.consensus == 1 || networkNow != null) return;
            if (effectiveProjectKey.Length > 0 || !string.IsNullOrEmpty(relay)) return;
            if (!string.IsNullOrEmpty(Environment.GetEnvironmentVariable("PURR_PROJECT_KEY"))) return;
            testRelaySaid = true;
            if (statusNow.consensus == 2)
            {
                UnityEngine.Debug.LogWarning("Purr: this Consensus room has no PurrNet project, which works only in the editor and in a web build published to a temporary link. " +
                                             "Any other build can't open or join rooms until you link one, which is free, in Project Settings > PurrNet Cheetah.", this);
                return;
            }
            UnityEngine.Debug.LogWarning("Purr: this room is on PurrNet's shared test relay, which is for testing only. " +
                                         "Before you release, link a PurrNet project in Project Settings > PurrNet Cheetah.", this);
        }

        static string RegionOf(string own)
        {
            if (!string.IsNullOrWhiteSpace(own)) return own.Trim();
            if (!string.IsNullOrWhiteSpace(PurrBuilt.Region)) return PurrBuilt.Region.Trim();
            return FindHosting == null ? "" : (FindHosting().region ?? "").Trim();
        }

        void HostingWords(List<string> words)
        {
            var mode = HostingOf(hostingMode); // Once a network is taken away
            // A NetworkManager's game that connects to a dedicated server by itself: the project's mode isn't of its matches
            if (mode == PurrHostingMode.SinglePlayer && waitingNetwork != null) mode = PurrHostingMode.PlayerHosted;
            words.Add("--hosting"); // Each is said: the embed's own default is Consensus
            words.Add(mode switch
            {
                PurrHostingMode.PlayerHosted => "player",
                PurrHostingMode.DedicatedServer => "dedicated",
                PurrHostingMode.SinglePlayer => "single",
                _ => "consensus",
            });
            if (mode != PurrHostingMode.Consensus) return;
            var where = RegionOf(region);
            if (where.Length == 0) return;
            words.Add("--region");
            words.Add(where);
        }

#if UNITY_EDITOR
        // Why the last game this editor ran can't use Consensus, or null: the Inspector's (Editor/PurrRunnerEditor.cs)
        internal static string ConsensusRefused { get; private set; }

        Task<string> registering;
        CancellationTokenSource registeringEnds;

        void ConsensusStart()
        {
            if (embed == IntPtr.Zero) return;
            library.ConsensusRegisters(embed, 1);
            ConsensusRefused = null;
            var why = library.ConsensusRefusal(embed);
            if (why == null) return;
            var length = 0;
            while (why[length] != 0) length++;
            ConsensusRefused = Encoding.UTF8.GetString(why, length);
        }

        void ConsensusFrame()
        {
            if (embed == IntPtr.Zero) return;
            // Opening one of its own, or of the NetworkManager's, which the match waits in
            if (statusNow.consensus != 1 && !(networkNow is IConsensusNetwork && state == PurrSessionState.Connecting))
            {
                if (registering != null) ConsensusStop(); // It took too long, or its room was left: the game said so
                return;
            }
            var simulation = stackalloc byte[32];
            uint players = 0;
            if (library.ConsensusUnregistered(embed, simulation, &players) == 0) return;
            if (registering == null)
            {
                registeringEnds = new CancellationTokenSource();
                registering = RegisterBuild(simulation, players, registeringEnds.Token);
            }
            if (!registering.IsCompleted) return;
            string why;
            try
            {
                why = registering.GetAwaiter().GetResult();
            }
            catch (Exception e)
            {
                why = e.Message;
            }
            ConsensusStop();
            fixed (byte* text = Encoding.UTF8.GetBytes((why ?? "") + "\0")) library.ConsensusRegistered(embed, text);
        }

        void ConsensusStop()
        {
            registering = null;
            registeringEnds?.Cancel();
            registeringEnds?.Dispose();
            registeringEnds = null;
        }

        Task<string> RegisterBuild(byte* simulation, uint players, CancellationToken token)
        {
            var build = new StringBuilder(64);
            for (var i = 0; i < 32; i++) build.Append(simulation[i].ToString("x2"));
            // A relay on this machine is a test's, whose registry its fixture names: no signed-in account goes to it
            var address = string.IsNullOrEmpty(relay) ? Environment.GetEnvironmentVariable("PURR_RELAY") : relay;
            var local = address != null && address.StartsWith("http://", StringComparison.OrdinalIgnoreCase);
            var editor = networkNow is IConsensusNetwork its ? PurrConsensusRegistration.Capture(its.Project, its.Local)
                : PurrConsensusRegistration.Capture(effectiveProjectKey, local);
            return PurrConsensusRegistration.RegisterMatch(editor, build.ToString(), players, token);
        }
#else
        void ConsensusStart() { }
        void ConsensusFrame() { }
        void ConsensusStop() { }
#endif
    }
}
