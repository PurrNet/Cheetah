// How this machine joins a Consensus match that's under way: the game's `lateJoiners` and `lateJoinLimit` settings unless
// the runner has its own. Each player's machine goes by its own, so nobody in the match can decide it for another.

using System.Collections.Generic;
using System.Globalization;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    /// <summary>How a player who joins a Consensus match under way gets its state (<c>PurrRunner.lateJoiners</c>).</summary>
    public enum PurrLateJoiners
    {
        /// <summary>What Project Settings &gt; PurrNet Cheetah &gt; Match or <c>[assembly: Settings]</c> says.</summary>
        [InspectorName("Project Setting")] ProjectDefault = 0,
        /// <summary>
        /// Plays every tick since the start on this machine, so a cheater can't give it a false state. If that would take
        /// longer than the time limit, it takes a player's copy instead.
        /// </summary>
        Checked = 1,
        /// <summary>The same with no time limit: it never takes a copy, however long the join takes.</summary>
        AlwaysChecked = 2,
        /// <summary>Takes a player's copy right away, for the fastest joins.</summary>
        NeverChecked = 3,
    }

    public sealed unsafe partial class PurrRunner
    {
        internal const int DefaultLateJoinLimit = 20, MostLateJoinLimit = 3600;
        internal const string LateJoinersField = nameof(ownLateJoiners), LateJoinLimitField = nameof(ownLateJoinLimit);

        [Tooltip("How this machine gets the state of a Consensus match that's under way.\n\nChecked: plays every tick since the start itself, so a cheater can't give it a false one. If that would take too long, it takes a player's copy instead.\n\nAlways Checked: never takes a copy, however long the join takes.\n\nNever Checked: takes a player's copy right away, for the fastest joins.")]
        [SerializeField] PurrLateJoiners ownLateJoiners;

        [Tooltip("With Checked, how many seconds this machine may take to play the match from its start. If it would take longer, it takes a player's copy of the match instead.")]
        [Range(1, MostLateJoinLimit)]
        [SerializeField] int ownLateJoinLimit = DefaultLateJoinLimit;

        /// <summary>
        /// How this machine joins a Consensus match that's under way, over the game's <c>lateJoiners</c> setting. Setting
        /// it applies to the next join, so a game can always check its ranked matches and never those among friends.
        /// </summary>
        public PurrLateJoiners lateJoiners
        {
            get => ownLateJoiners;
            set
            {
                if (value < PurrLateJoiners.ProjectDefault || value > PurrLateJoiners.NeverChecked)
                {
                    Debug.LogError($"Purr: PurrRunner.lateJoiners takes one of PurrLateJoiners' values, not {(int)value}.", this);
                    return;
                }
                ownLateJoiners = value;
                SayLateJoin();
            }
        }

        /// <summary>
        /// With <c>PurrLateJoiners.Checked</c>, how many seconds this machine may take to play the match from its start
        /// before it takes a player's copy instead: 1 to 3600, 20 unless you set it. Set <c>lateJoiners</c> to
        /// <c>Checked</c> first: the others have no limit.
        /// </summary>
        public int lateJoinLimit
        {
            get => ownLateJoinLimit;
            set
            {
                if (value < 1 || value > MostLateJoinLimit)
                {
                    Debug.LogError($"Purr: PurrRunner.lateJoinLimit takes 1 to {MostLateJoinLimit} seconds, not {value}. For no limit, set lateJoiners to PurrLateJoiners.AlwaysChecked.", this);
                    return;
                }
                if (ownLateJoiners != PurrLateJoiners.Checked)
                {
                    Debug.LogError($"Purr: PurrRunner.lateJoinLimit is only used with PurrLateJoiners.Checked, and this runner's lateJoiners is {ownLateJoiners}. Set lateJoiners to PurrLateJoiners.Checked first.", this);
                    return;
                }
                ownLateJoinLimit = value;
                SayLateJoin();
            }
        }

        /// <summary>
        /// How far this machine is on its way into the match, from 0 to 1, for a loading bar: 1 once it's in, and 0
        /// outside a match. It never goes back during a join.
        /// </summary>
        public float joinProgress => statusNow.joinProgress;

        void SayLateJoin()
        {
            if (embed == System.IntPtr.Zero) return;
            // As purr_embed_late_join takes it
            library.LateJoin(embed, ownLateJoiners switch
            {
                PurrLateJoiners.Checked => Mathf.Clamp(ownLateJoinLimit, 1, MostLateJoinLimit),
                PurrLateJoiners.AlwaysChecked => -1,
                PurrLateJoiners.NeverChecked => -2,
                _ => 0,
            });
        }

        // To a game that starts (purr/embed.h, --late-joiners)
        void LateJoinWords(List<string> words)
        {
            if (ownLateJoiners == PurrLateJoiners.ProjectDefault) return;
            words.Add("--late-joiners");
            words.Add(ownLateJoiners switch
            {
                PurrLateJoiners.AlwaysChecked => "always",
                PurrLateJoiners.NeverChecked => "never",
                _ => Mathf.Clamp(ownLateJoinLimit, 1, MostLateJoinLimit).ToString(CultureInfo.InvariantCulture),
            });
        }
    }
}
