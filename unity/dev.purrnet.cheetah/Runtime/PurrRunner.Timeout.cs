// How long a silent machine stays in a match: the game's `timeout` setting unless the runner overrides it.
// On PurrNet's transports nobody is dropped for silence, and the transport's own timeout decides.

using System.Collections.Generic;
using System.Globalization;
using UnityEngine;
#if UNITY_EDITOR
using UnityEngine.SceneManagement;
#endif

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrRunner
    {
        internal const int DefaultTimeout = 5, LeastTimeout = 2, MostTimeout = 3600;
        internal const string TimeoutField = nameof(ownTimeout), OverrideTimeoutField = nameof(overrideTimeout);

        [Tooltip("How many seconds a player can go silent before they're dropped from the match, and how long players wait for a silent host. On PurrNet, its transport's own timeout is used instead.")]
        [Min(LeastTimeout)]
        [SerializeField] int ownTimeout = DefaultTimeout;

        [Tooltip("On: this runner's Timeout is used. Off: the game's, from Project Settings > PurrNet Cheetah > Match or [assembly: Settings].")]
        [SerializeField] bool overrideTimeout;

        /// <summary>
        /// How many seconds a silent player stays in the match before they're dropped, and how long this machine waits
        /// for a silent host. 0: the game's <c>timeout</c> setting. Setting it applies at once. On PurrNet's transports
        /// it isn't used, as their own timeout decides.
        /// </summary>
        public int timeout
        {
            get => overrideTimeout ? Mathf.Clamp(ownTimeout, LeastTimeout, MostTimeout) : 0;
            set
            {
                if (value != 0 && (value < LeastTimeout || value > MostTimeout))
                {
                    Debug.LogError($"Purr: PurrRunner.timeout takes {LeastTimeout} to {MostTimeout} seconds, or 0 for the game's setting, not {value}.", this);
                    return;
                }
                overrideTimeout = value != 0;
                if (overrideTimeout) ownTimeout = value;
                if (embed != System.IntPtr.Zero) library.Timeout(embed, (uint)value);
            }
        }

        // To a game that starts (purr/embed.h, --timeout)
        void TimeoutWords(List<string> words)
        {
            if (timeout == 0) return;
            words.Add("--timeout");
            words.Add(timeout.ToString(CultureInfo.InvariantCulture));
        }

#if UNITY_EDITOR
        // The timeout of the project's build, for its dedicated server: the first runner's of its scenes that overrides
        // the game's, 0 for the game's, and `others` whether another runner's is another
        internal static int TimeoutOfBuild(out bool others)
        {
            var said = new List<int>();
            EachSceneOfBuild(scene =>
            {
                foreach (var root in scene.GetRootGameObjects())
                {
                    foreach (var runner in root.GetComponentsInChildren<PurrRunner>(true)) said.Add(runner.timeout);
                }
            });
            var first = said.Find(seconds => seconds != 0);
            others = said.Exists(seconds => seconds != first);
            return first;
        }
#endif
    }
}
