// What each player's camera sees, as their input says: the runner sends this machine's Camera.main in every input,
// whatever the game reads, so simulated code reads any player's. The simulation's
// PurrPlayerCamera, by its Unity names.

using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A player's camera as their input says, every tick: where it is, how it's turned and its lens. Read it in
    /// simulated code and native views to cull or draw what that player sees.
    /// </summary>
    public struct PlayerCamera
    {
        /// <summary>Where the camera is, to a tenth of a millimetre.</summary>
        public Vector3 position;

        /// <summary>How it's turned, to 1/16777216 of a turn about each axis.</summary>
        public Quaternion rotation;

        /// <summary>The vertical field of view in degrees, to a hundredth.</summary>
        public float fieldOfView;

        /// <summary>Width over height, to 1/10000.</summary>
        public float aspect;

        /// <summary>The near clip plane's distance, to the millimetre.</summary>
        public float nearClipPlane;

        /// <summary>The far clip plane's distance, to the millimetre.</summary>
        public float farClipPlane;

        /// <summary>Whether the camera is orthographic.</summary>
        public bool orthographic;

        /// <summary>Half the orthographic view's height, to the millimetre.</summary>
        public float orthographicSize;

        /// <summary>
        /// The player's camera as their input in this tick says. A player who isn't in the match gives the host's.
        /// Zeros before their first input, and where no camera is tagged MainCamera on their machine.
        /// </summary>
        public static PlayerCamera Of(PlayerID player) => throw PlainCSharp.Simulated("PlayerCamera.Of");
    }
}
