// A plain script of another assembly than the classes it reads: what it reads of them is said to the runtime as this
// assembly loads, since their own assembly was woven without knowing of it.

using Fixture;
using UnityEngine;

namespace Elsewhere
{
    public class Hud : MonoBehaviour
    {
        public Quiet quiet;
        public Body body;
        public float shown;
        public bool tagged;
        public Launcher pointed;

        void Update()
        {
            shown = quiet.value + body.unread + body.Score + body.mass;
            tagged = body.GetComponent<Tag>() != null;
            pointed = body.partner; // A reference by its class: Launcher is one the runtime follows from here on
        }

        // Another assembly's [Local] fields written: one the simulation's own code reads, one it doesn't, and one
        // that is a property
        public void Mark(float seen)
        {
            body.seen = seen;
            body.counted = 9;
            body.Glow = 4;
        }

        // ...and one it only writes: lost, and said here too
        public void Draw() => body.drawn = 2;

        // A list of the game's own structs, shown here as in its own assembly; and a list of text, which isn't: said
        // here too
        public int Count() => body.customs.Count + body.names.Count;

        // What is no value of the match's, read: Unity's object the Inspector set, and a curve's keys, which the match
        // never changes. Plain C#'s own: nothing is said of them, nor told to the runtime
        public Tower tower;
        public bool Looks() => body.sparks != null && tower.ramp != null;
    }
}
