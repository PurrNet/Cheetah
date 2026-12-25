// What the simulation's code asks of the player's camera and screen:
// `Camera.main.ScreenPointToRay(Input.mousePosition)` in a [Simulate] method is a
// field of the player's input, which Unity works out on the player's machine every frame. The package's generator
// writes, for each assembly whose simulated code asks such things, a sampler that works each out with Unity's camera
// and hooks it up here as the game loads; the runner calls it every frame, before the game's frame, with where the
// pointer is as the runner read it (a test's, a bot's or a replay's where they set it: PurrRunner.editInput), and keeps
// what it says in the game's local singleton `UnityScreen`, which the input's `Sample` copies.
//
// Public for the generated code and the runner alone: a game calls none of it.

using System.Collections.Generic;
using System.ComponentModel;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Samples the camera and screen for simulated code. Called by generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public static class ScreenSampling
    {
        /// <summary>Writes the requested values in the order of the singleton's fields.</summary>
        public delegate void Sampler(float[] into);

        /// <summary>The mouse position this frame, in pixels from the bottom left.</summary>
        public static Vector3 mousePosition;

        /// <summary>
        /// The pointer position this frame: the first finger's if one is down, otherwise the mouse's.
        /// </summary>
        public static Vector2 pointerPosition;

        /// <summary>
        /// The position of finger <paramref name="n"/> this frame, in pixels from the bottom left. Zero if there is no
        /// such finger.
        /// </summary>
        public static Vector2 TouchPosition(int n) => n >= 0 && n < touchCount ? touchPositions[n] : default;

        /// <summary>
        /// A rotation's pitch, yaw and roll in degrees, from 0 to 360, as <c>eulerAngles</c> gives them. A roll of less than a
        /// thousandth of a degree, which is the rotation's own rounding, is 0, so a camera that never rolls sends none.
        /// </summary>
        public static Vector3 Angles(Quaternion q)
        {
            double x = q.x, y = q.y, z = q.z, w = q.w, size = x * x + y * y + z * z + w * w;
            if (!(size > 0)) return default;
            var two = 2 / size;
            double ahead = two * (x * z + w * y), down = two * (w * x - y * z), front = 1 - two * (x * x + y * y);
            var level = global::System.Math.Sqrt(ahead * ahead + front * front);
            var pitch = global::System.Math.Atan2(down, level);
            // Straight up or down, a yaw and a roll turn alike: all of it is yaw, as Unity says it
            if (level < 1e-5) return new Vector3 { x = Degrees(pitch), y = Degrees(global::System.Math.Atan2(two * (w * y - x * z), 1 - two * (y * y + z * z))) };
            var roll = global::System.Math.Atan2(two * (x * y + w * z), 1 - two * (x * x + z * z));
            return new Vector3 { x = Degrees(pitch), y = Degrees(global::System.Math.Atan2(ahead, front)), z = global::System.Math.Abs(roll) < 1.7e-5 ? 0f : Degrees(roll) };
        }

        /// <summary>A direction's pitch and yaw in degrees, from 0 to 360.</summary>
        public static Vector3 Angles(Vector3 direction)
        {
            double x = direction.x, y = direction.y, z = direction.z;
            return new Vector3 { x = Degrees(global::System.Math.Atan2(-y, global::System.Math.Sqrt(x * x + z * z))), y = Degrees(global::System.Math.Atan2(x, z)) };
        }

        static float Degrees(double radians)
        {
            var degrees = (float)(radians * (180 / global::System.Math.PI));
            if (degrees < 0f) degrees = (float)(radians * (180 / global::System.Math.PI) + 360);
            return degrees >= 360f ? 0f : degrees;
        }

        /// <summary>The position of the primary touch this frame.</summary>
        public static Vector2 primaryTouchPosition;

        // The runner's (Runtime/CSharp/PurrScreen.cs): the fingers' places, as many as the simulation's touch screen has
        internal static readonly Vector2[] touchPositions = new Vector2[10];
        internal static int touchCount;

        struct Entry
        {
            public string Singleton;
            public int Numbers;
            public Sampler Sample;
        }

        static readonly List<Entry> samplers = new List<Entry>();
        static bool saidNoCamera;
        static int lastMissingFrame;

        /// <summary>Registers the sampler of a local singleton, replacing any earlier one.</summary>
        public static void Add(string singleton, int numbers, Sampler sample)
        {
            for (var i = 0; i < samplers.Count; i++)
            {
                if (samplers[i].Singleton != singleton) continue;
                samplers[i] = new Entry { Singleton = singleton, Numbers = numbers, Sample = sample };
                return;
            }
            samplers.Add(new Entry { Singleton = singleton, Numbers = numbers, Sample = sample });
        }

        /// <summary>Warns once per Play session if Camera.main stays unavailable across frames.</summary>
        public static void NoCamera()
        {
            if (saidNoCamera) return;
            // A scene or player camera can be replaced between frames. Several assemblies can sample in one.
            int frame = Time.frameCount;
            bool consecutive = lastMissingFrame == unchecked(frame - 1);
            lastMissingFrame = frame;
            if (!consecutive) return;
            saidNoCamera = true;
            Debug.LogWarning("Purr: simulated code reads Camera.main, which is unavailable. Camera values are zero until the player's camera is active, enabled and tagged MainCamera.");
        }

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void StartOver()
        {
            saidNoCamera = false;
            lastMissingFrame = -2;
        }

        // The runner's (Runtime/CSharp/PurrScreen.cs)
        internal static int Count => samplers.Count;
        internal static string SingletonAt(int i) => samplers[i].Singleton;
        internal static int NumbersAt(int i) => samplers[i].Numbers;
        internal static void SampleAt(int i, float[] into) => samplers[i].Sample(into);
    }
}
