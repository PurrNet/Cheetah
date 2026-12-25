// The transports' tests' own check of who joins (AuthTests.cs). The auth steps of unity/tests/transports.mjs name it in
// the game's settings, and no other step does, so every other match takes anyone.
using System;
using System.Collections.Generic;
using System.Threading.Tasks;
using PurrNet.Cheetah;

namespace Identities
{
    public sealed class DoorTicket
    {
        public string word, name;
        public int[] numbers = { 1, 2, 3 };
    }

    public sealed class DoorAuth : MatchAuthenticator<DoorTicket>
    {
        // What this machine says to be let in, and what it was asked as the host
        public static string word = "open", name = "host";
        public static readonly List<string> asked = new List<string>();

        public DoorAuth()
        {
            var shut = Environment.GetEnvironmentVariable("DOOR_SHUT"); // As one that needs a key the machine hasn't
            if (!string.IsNullOrEmpty(shut)) throw new InvalidOperationException(shut);
        }

        protected override async Task<DoorTicket> GetClientPayload()
        {
            await Task.Delay(50); // As a store takes a moment to make one
            if (word == "none") throw new InvalidOperationException("The store isn't running: start it, then join.");
            return new DoorTicket { word = word, name = name };
        }

        protected override async Task<AuthenticationResult> ValidateClientPayload(DoorTicket ticket)
        {
            asked.Add(ticket.word);
            await Task.Delay(50);
            if (ticket.word == "crash") throw new InvalidOperationException("the store is down");
            return ticket.word == "open" && ticket.numbers.Length == 3 ? AuthenticationResult.Accept(ticket.name) : AuthenticationResult.Deny($"Not with “{ticket.word}”.");
        }
    }
}
