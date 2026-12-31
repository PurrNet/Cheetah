// Where a PurrRunner starts a match by itself: PurrNet's StartFlags, by the same names.
using System;
using System.IO;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    /// <summary>
    /// Where a <see cref="PurrRunner"/> starts, hosts or joins a match by itself as the game starts. As PurrNet's
    /// StartFlags. Anywhere else, the match starts once the game calls <c>Session</c>.
    /// </summary>
    [Flags]
    public enum PurrStartFlags
    {
        /// <summary>Nowhere.</summary>
        None = 0,
        /// <summary>The editor, when you press Play.</summary>
        Editor = 1,
        /// <summary>
        /// A clone of the editor: another editor on a copy of the project, as ParrelSync and Multiplayer Play Mode make.
        /// </summary>
        Clone = 2,
        /// <summary>A built player with a window.</summary>
        ClientBuild = 4,
        /// <summary>A build made for a server (UNITY_SERVER), or a built player run with -batchmode.</summary>
        ServerBuild = 8,
    }

    /// <summary>Which of <see cref="PurrStartFlags"/> this process is. As PurrNet's ApplicationContext.</summary>
    public static class PurrStartContext
    {
#if UNITY_EDITOR
        static bool? clone;

        /// <summary>Whether this editor is a clone: its Assets folder is a link to another project's.</summary>
        public static bool IsClone
        {
            get
            {
                if (clone.HasValue) return clone.Value;
                try
                {
                    clone = new DirectoryInfo("Assets").Attributes.HasFlag(FileAttributes.ReparsePoint);
                }
                catch (IOException)
                {
                    clone = false;
                }
                catch (UnauthorizedAccessException)
                {
                    clone = false;
                }
                return clone.Value;
            }
        }

        /// <summary>Whether this is the editor, and not a clone of it.</summary>
        public static bool IsMainEditor => !IsClone;

        /// <summary>Whether this is a server build, or a build started with no window (<c>-batchmode</c>).</summary>
        public static bool IsServerBuild => false;

        /// <summary>Whether this is a build that players play.</summary>
        public static bool IsClientBuild => false;
#else
        public static bool IsClone => false;

        /// <summary>Whether this is the editor, and not a clone of it.</summary>
        public static bool IsMainEditor => false;
#if UNITY_SERVER
        /// <summary>Whether this is a server build, or a build started with no window (<c>-batchmode</c>).</summary>
        public static bool IsServerBuild => true;

        /// <summary>Whether this is a build that players play.</summary>
        public static bool IsClientBuild => false;
#else
        /// <summary>Whether this is a server build, or a build started with no window (<c>-batchmode</c>).</summary>
        public static bool IsServerBuild => Application.isBatchMode;

        /// <summary>Whether this is a build that players play.</summary>
        public static bool IsClientBuild => !Application.isBatchMode;
#endif
#endif

        /// <summary>Whether this process is one <paramref name="flags"/> names.</summary>
        public static bool Has(PurrStartFlags flags) =>
            ((flags & PurrStartFlags.Editor) != 0 && IsMainEditor)
            || ((flags & PurrStartFlags.Clone) != 0 && IsClone)
            || ((flags & PurrStartFlags.ClientBuild) != 0 && IsClientBuild)
            || ((flags & PurrStartFlags.ServerBuild) != 0 && IsServerBuild);

        /// <summary>What this process is, by the flag's name.</summary>
        public static string Name => IsClone ? "a clone" : IsMainEditor ? "the editor" : IsServerBuild ? "a server build" : "a client build";
    }
}
