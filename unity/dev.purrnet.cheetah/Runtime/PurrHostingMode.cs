using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    /// <summary>How <c>Session.Open()</c> lets others join a match that no PurrNet network carries.</summary>
    public enum PurrHostingMode
    {
        /// <summary>What Project Settings &gt; PurrNet Cheetah says. A runner saved before the setting existed has this.</summary>
        [InspectorName("Project Setting")] ProjectDefault = 0,
        /// <summary>The player who opens the match runs it for the others.</summary>
        PlayerHosted = 1,
        /// <summary>No player hosts: the relay orders inputs, every machine runs the match, and it goes on when anyone leaves.</summary>
        Consensus = 2,
    }
}
