using System;
using System.Collections.Generic;
using System.Text;
using System.Threading.Tasks;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // Who joins, where the game names an authenticator: the match asks this machine for a proof as it joins, and for a
    // check of each proof as it hosts (purr/embed.h, "Who the players are"), and the game's class answers both on the
    // main thread, over as many frames as it takes. With none named nothing here runs.
    public sealed unsafe partial class PurrRunner
    {
        struct Checking
        {
            public ulong id;
            public Task<(string account, string message)> task;
        }

        // purr_embed_who: who finds out who joins
        const byte WhoAnyone = 0, WhoChecked = 1, WhoNetwork = 2;

        byte who;                        // What the game was last told
        Task<byte[]> proving;            // The proof this machine's join waits for
        readonly List<Checking> checking = new List<Checking>();
        string turnedAway;               // While no game runs: what the network's server said as it let this machine in no further ("" after a script reload)

        void AuthenticationStart()
        {
            who = WhoAnyone;
            proving = null;
            checking.Clear();
            turnedAway = null;
            if (Application.isPlaying) Authenticates();
        }

        void Authenticates()
        {
            var now = networkNow is IPurrNetworkAuthentication own && own.Authenticates ? WhoNetwork
                : PurrAuthentication.Named != null ? WhoChecked : WhoAnyone;
            if (now != who && library.Authenticates(embed, now)) who = now;
        }

        // After the game's frame: what it asks now, and the answers that came
        void Authenticate()
        {
            if (!Application.isPlaying) return;
            Authenticates();
            if (who != WhoChecked) return;
            if (library.ProofWanted(embed) != 0)
            {
                try
                {
                    proving = PurrAuthentication.Prove();
                }
                catch (Exception e)
                {
                    proving = Task.FromException<byte[]>(e);
                }
            }
            if (proving != null && proving.IsCompleted)
            {
                var done = proving;
                proving = null;
                if (Why(done, out var thrown))
                {
                    Debug.LogException(thrown, this);
                    fixed (byte* p = string.IsNullOrEmpty(thrown.Message) ? null : Utf8(thrown.Message)) library.ProveFailed(embed, p); // Null: the match's words
                }
                else
                {
                    var proof = done.Result ?? Array.Empty<byte>();
                    fixed (byte* p = proof) library.Prove(embed, p, (uint)proof.Length);
                }
            }
            PurrEmbedCheck check;
            while (library.CheckNext(embed, &check) != 0)
            {
                var bytes = new byte[check.size];
                new ReadOnlySpan<byte>(check.proof, bytes.Length).CopyTo(bytes);
                Task<(string, string)> task;
                try
                {
                    task = PurrAuthentication.Check(bytes);
                }
                catch (Exception e)
                {
                    task = Task.FromException<(string, string)>(e);
                }
                checking.Add(new Checking { id = check.id, task = task });
            }
            for (var i = 0; i < checking.Count; i++)
            {
                var one = checking[i];
                if (!one.task.IsCompleted) continue;
                checking.RemoveAt(i--);
                string account = null, message = null;
                var broke = Why(one.task, out var thrown);
                if (broke) Debug.LogException(thrown, this);
                else (account, message) = one.task.Result;
                if (!string.IsNullOrEmpty(account))
                {
                    var bytes = Encoding.UTF8.GetBytes(account);
                    fixed (byte* p = bytes) library.CheckAnswer(embed, one.id, p, (uint)bytes.Length, null);
                }
                else
                {
                    fixed (byte* p = broke ? null : Utf8(message)) library.CheckAnswer(embed, one.id, null, 0, p); // Null: the match's words
                }
            }
        }

        static byte[] Utf8(string text) => Encoding.UTF8.GetBytes((text ?? "") + "\0");

        static bool Why(Task done, out Exception thrown)
        {
            thrown = done.Exception != null ? done.Exception.GetBaseException() : done.IsCanceled ? new OperationCanceledException() : null;
            return thrown != null;
        }

        // The network's server (PurrNet's) turned this machine away before there was a match to join: what status and
        // message say until a game starts, and what Session.Disconnected says, in a menu's scene with no runner too
        internal static void TurnedAway(string message)
        {
            var runner = current;
            if (runner != null)
            {
                if (!runner.waitingNow) return; // Its game runs on another network
                runner.turnedAway = message;
                runner.statusNow.reason = (uint)PurrDisconnect.Denied;
            }
            Disconnected?.Invoke(PurrDisconnect.Denied, message);
        }
    }
}
