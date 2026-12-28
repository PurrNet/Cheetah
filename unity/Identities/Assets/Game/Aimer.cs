using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // What a plain script sets every frame (PurrRunner.SetInput), and every tick sends (AimTests.cs)
    public struct Stick : IInput
    {
        public float yaw;
        public Vector2 lean;
        public bool fire;
        public Grip grip;
        [Accumulate] public Vector2 kick; // What moved in the frame it is set in
        [Accumulate] public bool tap;
    }

    // The game's other input, which another script sets on its own
    public struct Pedals : IInput
    {
        public float push;
        public bool hop;
        public TrackedTransform hand;
        [Precision(0.01f)] public TrackedTransform knee;
    }

    public enum Grip { Loose, Firm }

    // Turns toward where the player points (the Aim scene, made by Assets/Editor/AimSetup.cs; AimTests.cs plays it).
    // `Camera.main` in a [Simulate] method is the camera of the player who owns this object, on that player's
    // machine: Unity works the ray out there every frame, and the player's input sends it. Nobody owns this one, so
    // the ray is the host's. The same of a finger: how many there are, and the ray through the first.
    public class Aimer : SimulatedIdentity
    {
        public Vector3 aim, fingerAim, eye, ahead, over;
        public Quaternion turn;
        public float yaw;
        public int ticks, fingers, touched;
        public float stickYaw;
        public Vector2 lean;
        public int fired;
        public Vector2 kicked;
        public int tapped;
        public Grip grip;
        public float pushed, pushedAt;
        public int hops;
        public Vector3 handAt, kneeAt;
        public Quaternion handTurn;

        [Simulate]
        void Aim()
        {
            Ray ray = Camera.main.ScreenPointToRay(Input.mousePosition);
            aim = ray.direction;
            transform.rotation = Quaternion.LookRotation(ray.direction);
            // The camera itself: where it is, and how it's turned, sent as its angles
            eye = Camera.main.transform.position;
            ahead = Camera.main.transform.forward;
            over = Camera.main.transform.up;
            turn = Camera.main.transform.rotation;
            yaw = Camera.main.transform.eulerAngles.y;
            ticks++;
            fingers = Input.touchCount;
            if (Input.touchCount > 0 && Input.GetTouch(0).phase == TouchPhase.Began) touched++;
            fingerAim = Camera.main.ScreenPointToRay(Input.GetTouch(0).position).direction;
        }

        [Simulate]
        void Steer(in Stick stick)
        {
            stickYaw = stick.yaw;
            lean = stick.lean;
            grip = stick.grip;
            if (stick.fire) fired++;
            kicked += stick.kick;
            if (stick.tap) tapped++;
        }

        // Both inputs
        [Simulate]
        void Pedal(in Pedals pedals, in Stick stick)
        {
            pushed = pedals.push;
            pushedAt = stick.yaw;
            if (pedals.hop) hops++;
            handAt = pedals.hand.position;
            handTurn = pedals.hand.rotation;
            kneeAt = pedals.knee.position;
        }
    }
}
