// A class whose fields name other objects' bodies, wheels, animators and character controllers, each of which the match keeps as the entity that has it: plain
// C# that reads one is handed the component on the object showing that entity, and what it writes of a [Local] one, or
// passes to a command, is sent as that entity. One only plain C# uses stays Unity's own.

using System;
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Views
{
    [Serializable]
    public struct Axle
    {
        public PurrWheelCollider left;
        public bool motor;
    }

    public class Convoy : SimulatedIdentity
    {
        public PurrRigidbody towed;
        public PurrRigidbody2D flat;
        public PurrWheelCollider loaded;
        public List<PurrWheelCollider> wheels;
        public List<Axle> axles;
        public Axle steering;
        [Local] public PurrRigidbody aimed;
        public PurrAnimator rider;
        public PurrCharacterController walker;
        public CharacterController climber;
        public PurrWheelCollider spare; // The facts say it's Unity's: no simulated code uses it
        public int seen;

        [View]
        void Show()
        {
            seen = 0;
            if (towed != null) seen++;
            if (flat != null) seen++;
            if (loaded != null && loaded.isGrounded) seen++;
            foreach (var wheel in wheels)
                if (wheel != null) seen++;
            foreach (var axle in axles)
                if (axle.motor && axle.left != null) seen++;
            if (steering.left != null) seen++;
            if (rider != null) seen++;
            if (walker != null) seen++;
            if (climber != null) seen++;
            if (spare != null) seen++;
            aimed = towed;
        }

        [Command]
        public void Hitch(PurrRigidbody body, List<PurrWheelCollider> with, Axle axle, [Sender] PlayerID sender = default)
        {
            towed = body;
        }
    }
}
