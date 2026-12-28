// A Dedicated Server game in the editor: Play runs the project's server on this computer, as the start flags or the
// Inspector's button say, and this game joins it as a player's does (Editor/PurrLocalServer.cs builds and runs it).

using System;
using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // The server the editor runs beside Play
    internal interface IPurrLocalServer
    {
        // Runs it for `runner`, each of its matches starting with `opening`: null, or why it can't
        string Run(PurrRunner runner, byte[] opening);
        // It's this editor's, and hasn't ended
        bool running { get; }
        // ...and takes players
        bool listens { get; }
        // The game was built again since, while it runs
        bool outdated { get; }
        // Why it ended by itself, once: null for nothing new
        string Ended();
        void Stop();
    }

    public sealed unsafe partial class PurrRunner
    {
        internal static IPurrLocalServer LocalServer;

        bool startsServer; // The start flags have this editor run the server
        bool joinsServer;  // ...and this game joins it, once it takes players

        bool againJoins;   // A server made again for a new build of the game: whether this game joins it too...
        float againAt;     // ...when it starts at the latest, 0 for none...
        int againAfter;    // ...and how many builds this game had taken

        // As the game begins, before its first frame
        void ServerBegin()
        {
            againAt = 0f;
            if (startsServer) StartServer(joinsServer);
            else SayServerBuild();
        }

        // A Unity server build of a game whose server is Cheetah's own program has nothing to run
        void SayServerBuild()
        {
            if (Application.isEditor || !Application.isPlaying || !FlagsApply || hosting != PurrHostingMode.DedicatedServer) return;
            if (!PurrStartContext.IsServerBuild || !PurrStartContext.Has(startServerFlags)) return;
            Debug.LogError("Purr: this Unity server build runs no match, because Hosting Mode is Dedicated Server and that server is a program of its own, without Unity. " +
                           "Build it with Tools > PurrNet Cheetah > Build Dedicated Server.... To run matches in a Unity server build instead, set Hosting Mode to Player Hosted.", this);
        }

        // Runs the server on this computer, and joins it. For the start flags and the Inspector's button
        internal void StartServer(bool join)
        {
            joinsServer = false;
            if (embed == IntPtr.Zero || LocalServer == null) return;
            if (!LocalServer.running && HostsHere(port))
            {
                Debug.Log($"Purr: a server already runs on port {port} of this computer, so this game uses that one.", this);
                if (join) Request(PurrRequest.Connect, ServerAddress, port);
                return;
            }
            var why = LocalServer.Run(this, ServerOpening());
            if (why != null) Debug.LogError("Purr: the dedicated server didn't start: " + why, this);
            else joinsServer = join;
        }

        // What this game's matches run at, for the server's to
        internal string ServerWords()
        {
            var words = new List<string>();
            TickRateWords(words);
            TimeoutWords(words);
            return string.Join(" ", words);
        }

        void ServerFrame()
        {
            if (LocalServer == null) return;
            var ended = LocalServer.Ended();
            if (ended != null)
            {
                Debug.LogError("Purr: the dedicated server stopped: " + ended, this);
                joinsServer = false;
            }
            // Scripts changed while it plays: this game takes the new build, and a server of the last one isn't its any more
            else if (LocalServer.outdated)
            {
                againJoins = joinsServer || state != PurrSessionState.Offline;
                if (state != PurrSessionState.Offline) Request(PurrRequest.Leave);
                LocalServer.Stop();
                joinsServer = false;
                checkBuildRequested = true;
                againAfter = buildsTaken + buildsStartedOver;
                againAt = Time.realtimeSinceStartup + 2f;
            }
            // ...once it has it, whose scenes the server's matches start with. One that came out the same isn't taken
            if (againAt > 0f && (buildsTaken + buildsStartedOver != againAfter || Time.realtimeSinceStartup >= againAt))
            {
                againAt = 0f;
                StartServer(againJoins);
                if (LocalServer.running) Debug.Log("Purr: the game changed, so its dedicated server was built again and the match starts over.", this);
            }
            if (!joinsServer || !LocalServer.listens) return;
            joinsServer = false;
            if (state != PurrSessionState.Offline || statusNow.startHeld != 0) return; // The game went into another match meanwhile
            Request(PurrRequest.Connect, ServerAddress, port);
        }

        // What a match started here would open with, for the server's matches to: the scenes open in the editor
        byte[] ServerOpening()
        {
            var none = Array.Empty<byte>();
#if !UNITY_WEBGL || UNITY_EDITOR
            if (!holdsStarts || schema == null || !OpeningScenes(map)) return none; // The first scene of the build, by itself
            if (!Request(PurrRequest.Start)) return none; // Held, with the scenes in it (Requested)
            PurrEmbedStatus now;
            library.Status(embed, &now);
            if (now.startHeld == 0)
            {
                Request(PurrRequest.Leave);
                return none;
            }
            var room = library.OpeningTake(embed, null, 0);
            var opening = new byte[room];
            fixed (byte* bytes = opening) library.OpeningTake(embed, bytes, room);
            return opening;
#else
            return none;
#endif
        }
    }
}
