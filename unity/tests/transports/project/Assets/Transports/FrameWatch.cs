// How far apart this editor's frames came, at the worst, since a test's scene was loaded. An editor that stands still
// for seconds falls out of a match's time: a server keeps four seconds of ticks (HISTORY_SECONDS in
// engine/src/session.c), and a player further behind than that is sent the world again, which its `worldResends`
// counts (its `resyncs` are the worlds sent again because a tick came out otherwise on it, which a machine standing
// still is no cause of). A test that finds a second world says what this saw, and a frame a second
// or more late is said in the editor's log as it happens, which unity/tests/transports.mjs prints for both editors
// of a match that failed.

using UnityEngine;

namespace MatchTransportTests
{
    public sealed class FrameWatch : MonoBehaviour
    {
        public static float Longest; // Seconds between two frames, the most since the watch was made

        float last;

        void OnEnable()
        {
            Longest = 0;
            last = Time.realtimeSinceStartup;
        }

        void Update()
        {
            var now = Time.realtimeSinceStartup;
            var gap = now - last;
            last = now;
            if (gap > Longest) Longest = gap;
            if (gap >= 1f) Debug.Log($"[stall] this editor's frames came {gap:F1} s apart");
        }
    }
}
