// What each player's camera sees, as their input says: the runner sends this machine's current Camera3D, or a 2D
// match's canvas, in every input, whatever the game reads, so simulated code reads any player's. The simulation's
// PurrPlayerCamera, by Godot's names.

using System;
using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A player's camera as their input says, every tick: where it is, how it's turned and its lens. Read it in
    /// simulated code to cull or aim by what that player sees.
    /// </summary>
    public struct PlayerCamera
    {
        /// <summary>Where the camera is, to a tenth of a millimetre.</summary>
        public Vector3 Position;

        /// <summary>How it's turned, to 1/16777216 of a turn about each axis.</summary>
        public Quaternion Rotation;

        /// <summary>The vertical field of view in degrees, to a hundredth (a camera keeping its width has it converted).</summary>
        public float Fov;

        /// <summary>The viewport's width over its height, to 1/10000.</summary>
        public float Aspect;

        /// <summary>The near clip plane's distance, to the millimetre.</summary>
        public float Near;

        /// <summary>The far clip plane's distance, to the millimetre.</summary>
        public float Far;

        /// <summary>Whether the camera is orthogonal.</summary>
        public bool Orthographic;

        /// <summary>The orthogonal view's height, to the millimetre (a camera keeping its width has it converted).</summary>
        public float Size;

        /// <summary>
        /// The player's camera as their input in this tick says. A player who isn't in the match gives the host's.
        /// Zeros before their first input, and where their viewport has no current Camera3D. In a 2D match it's what
        /// their viewport shows of the canvas: Position is its middle and Size its height, in pixels.
        /// </summary>
        public static PlayerCamera Of(PlayerID player) => throw PlainCSharp.Simulated("PlayerCamera.Of");
    }
}
