using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    /// <summary>Who runs the game's matches, where no PurrNet network carries them.</summary>
    public enum PurrHostingMode
    {
        /// <summary>What Project Settings &gt; PurrNet Cheetah says. A runner saved before the setting existed has this.</summary>
        [InspectorName("Project Setting")] ProjectDefault = 0,
        /// <summary>The player who opens the match runs it for the others.</summary>
        PlayerHosted = 1,
        /// <summary>No player hosts: the relay orders inputs, every machine runs the match, and it goes on when anyone leaves.</summary>
        Consensus = 2,
        /// <summary>
        /// A server you deploy runs the matches, and players join it. <c>Session.Open()</c> has nothing to open.
        /// </summary>
        DedicatedServer = 3,
        /// <summary>One player and no network. <c>Session.Start()</c> starts the match, and nobody can join it.</summary>
        SinglePlayer = 4,
    }
}
