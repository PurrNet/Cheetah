// Where something tracked in the real world is, in a player's input: a headset, a hand, a phone. The simulation's
// TrackedTransform, by its Unity names.

using System;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Where something tracked in the real world is and how it's turned (a headset, a hand, a phone), as a field of
    /// your <c>IInput</c> struct. It's sent in small steps, a tenth of a millimetre unless <c>[Precision]</c> says
    /// coarser. On a bad connection it stays where it was last known, and other players' follow their motion for a moment.
    /// Set it from the tracked object's local position and rotation, so it's relative to the play area.
    /// </summary>
    [Serializable]
    public struct TrackedTransform
    {
        /// <summary>Where it is, to a tenth of a millimetre unless <c>[Precision]</c> says coarser.</summary>
        public Vector3 position;

        /// <summary>How it's turned, to about a hundredth of a degree.</summary>
        public Quaternion rotation;

        /// <summary>A tracked place and rotation, relative to the play area.</summary>
        public TrackedTransform(Vector3 position, Quaternion rotation)
        {
            this.position = position;
            this.rotation = rotation;
        }
    }
}
