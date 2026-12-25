using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using Debug = UnityEngine.Debug;
using Random = UnityEngine.Random;

namespace Identities
{
    // Unity's math a line each, in a match: SmoothDamp with the tick's step, the rolls inside a circle and a sphere,
    // a rotation's angles, a search that starts from infinity, and a logged warning. A test holds each eased value
    // against Unity's own function called as many times as the match has run ticks.
    public class Glider : SimulatedIdentity
    {
        public int ticks;
        public float beat; // One more each tick, as `ticks` is: a float, which Unity is shown blended between ticks
        public Vector3 goal = new Vector3(2, 1, -1);
        public float smoothTime = 0.3f;

        public float level, levelSpeed;         // Mathf.SmoothDamp toward 10, no limit, the tick's step
        public float limited, limitedSpeed;     // ...with a limit of 4 a second
        public float heading = 350, headingSpeed; // Mathf.SmoothDampAngle toward 10: the short way, through 360
        public Vector2 flat, flatSpeed;         // Vector2.SmoothDamp
        public Vector3 speed;                   // Vector3.SmoothDamp of the entity's own place, toward `goal`

        // The rolls: how many, how many lay inside, and the farthest
        public int rolls, inCircle, inSphere;
        public float farthestInCircle, farthestInSphere;

        // A rotation's angles, read: of a rotation made from angles, and of the entity's own
        public Vector3 angles, ownAngles;
        public float least;
        public int warned;

        public List<Vector3> bearings = new List<Vector3>(); // Every answer of Bearings, a kind after another, made in thirteen ticks

        [Simulate]
        void Glide()
        {
            ticks += 1;
            beat += 1f;
            level = Mathf.SmoothDamp(level, 10f, ref levelSpeed, smoothTime);
            limited = Mathf.SmoothDamp(limited, 10f, ref limitedSpeed, smoothTime, 4f);
            heading = Mathf.SmoothDampAngle(heading, 10f, ref headingSpeed, smoothTime);
            flat = Vector2.SmoothDamp(flat, new Vector2(3f, -4f), ref flatSpeed, smoothTime);
            transform.localPosition = Vector3.SmoothDamp(transform.localPosition, goal, ref speed, smoothTime);
        }

        [Simulate]
        void Roll()
        {
            Vector2 a = Random.insideUnitCircle;
            Vector3 b = Random.insideUnitSphere;
            rolls += 1;
            if (a.magnitude <= 1f) inCircle += 1;
            if (b.magnitude <= 1f) inSphere += 1;
            if (a.magnitude > farthestInCircle) farthestInCircle = a.magnitude;
            if (b.magnitude > farthestInSphere) farthestInSphere = b.magnitude;
        }

        [Simulate]
        void Turn()
        {
            Quaternion made = Quaternion.Euler(30f, 40f, 50f);
            angles = made.eulerAngles;
            transform.localRotation = Quaternion.Euler(0f, ticks, 0f);
            ownAngles = transform.localEulerAngles;

            // A search from infinity finds the least of what it is given
            float nearest = Mathf.Infinity;
            if (level < nearest) nearest = level;
            if (limited < nearest) nearest = limited;
            least = nearest;
        }

        [Simulate]
        void Bear()
        {
            int kind = bearings.Count / Bearings.Count;
            if (kind > 12) return;
            for (int i = 0; i < Bearings.Count; i++) bearings.Add(Bearings.Of(kind, i));
        }

        // The log's kinds, when a player asks: each is a line of the match's log that starts with its word
        [Command]
        public void Warn([Sender] PlayerID sender = default)
        {
            warned += 1;
            Debug.LogWarning("the glider has warned " + warned);
            Debug.LogError("the glider is past " + warned);
        }
    }
}
