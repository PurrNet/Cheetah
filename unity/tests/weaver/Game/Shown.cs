// The fixture's classes with shown lines: lines of a simulated class that
// only reach Unity's objects, which the lowering takes out of the simulation and the package's generator writes back
// as plain C# in a part of the class. Nothing generates here: each class's second part below is what the generator
// would have written, by hand, as Weaver.Game.identities.json is what the lowering would have.

using System;
using PurrNet.Cheetah;
using UnityEngine;

namespace Fixture
{
    public struct Raised : IEvent
    {
        public int by;
    }

    // A line shown once, handed a value and reading nothing of the object, and a line kept true from `level`. The
    // class has no plain code of its own: the frame stores `level` for the kept line, and that is all it is gone
    // through for.
    public partial class Lamp : SimulatedIdentity
    {
        public int level;
        public int ceiling = 10;
        public Animator animator;
        public AudioSource hum;

        [On<Raised>]
        void OnRaised(Raised raised)
        {
            level += raised.by;
            animator.SetInteger("Raised", raised.by);
            hum.pitch = level;
        }
    }

    partial class Lamp : IShownOnce, IShownKept
    {
        void Purr__Once0(int raised_by)
        {
            animator.SetInteger("Raised", raised_by);
        }

        void Purr__Kept0()
        {
            hum.pitch = level;
        }

        const int Purr__Line0 = 1928826991;

        bool IShownOnce.PurrPlay(int line, ref ShownValues values)
        {
            switch (line)
            {
                case Purr__Line0:
                    this.Purr__Once0(values.Int(0));
                    return true;
                default:
                    return false;
            }
        }

        [NonSerialized] int Purr__kept_level;

        void IShownKept.PurrShow(bool first)
        {
            bool changed0 = first || this.Purr__kept_level != this.level;
            if (!(changed0))
                return;
            this.Purr__kept_level = this.level;
            this.Purr__Kept0();
        }

        int IShownKept.PurrChanged(SimulatedIdentity[] shown, IntPtr[] rows, int start, int count)
        {
            var all = (Lamp[])shown;
            for (int at = start; at < count; at++)
            {
                if (rows[at] == IntPtr.Zero)
                    continue;
                var one = all[at];
                if (one.Purr__kept_level != one.level)
                    return at;
            }
            return count;
        }
    }

    // Lines shown once alone, which read nothing of the object: the class has no fill and no plain code of its own,
    // so no frame goes through it. What plays its lines is the event the game sends for each.
    public partial class Bell : SimulatedIdentity
    {
        public int rung;
        public ParticleSystem dust;
        public Animator animator;

        [On<Raised>]
        void OnRaised(Raised raised)
        {
            dust.Play();
            rung += 1;
            animator.SetInteger("Rung", raised.by + rung);
        }
    }

    partial class Bell : IShownOnce
    {
        void Purr__Once0()
        {
            dust.Play();
        }

        void Purr__Once1(int raised_by, int rung)
        {
            animator.SetInteger("Rung", raised_by + rung);
        }

        const int Purr__Line0 = 300452059;
        const int Purr__Line1 = 627183049;

        bool IShownOnce.PurrPlay(int line, ref ShownValues values)
        {
            switch (line)
            {
                case Purr__Line0:
                    this.Purr__Once0();
                    return true;
                case Purr__Line1:
                    this.Purr__Once1(values.Int(0), values.Int(1));
                    return true;
                default:
                    return false;
            }
        }
    }
}
