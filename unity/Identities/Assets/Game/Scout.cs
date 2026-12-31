using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    public enum Alarm
    {
        Quiet,
        Raised,
    }

    // A struct of the game's own as a field of a simulated class: plain C# reads it whole, a reference inside it too
    public struct Sighting
    {
        public Vector3 at;
        public int shots;
        public Alarm alarm;
        public Launcher of;
    }

    // A component that is a struct, given to the scout's entity as the match starts: what an Entity's GetComponent
    // answers with in plain C# is its value this frame
    public struct Badge : IComponent
    {
        public int rank;
    }

    // A placed object that watches the scene's launcher, and holds what plain C# reads of the match beyond numbers:
    // a reference to another entity by its class, one that names nothing, a
    // struct of the game's own, lists, and [Local] fields that go both ways between plain C# and the simulation's
    // view.
    public class Scout : SimulatedIdentity
    {
        public Launcher watched;                            // The scene's launcher, from the first tick on
        public Health nobody;                               // Names nothing, ever
        [System.NonSerialized] public Sighting last;        // What it saw of the launcher last tick (nothing Unity saves: Sighting isn't [Serializable])
        public List<int> counts = new List<int>();          // What its commands put in it and take out
        public List<Launcher> known = new List<Launcher>(); // The launcher, once
        [System.NonSerialized] public List<Sighting> seen = new List<Sighting>(); // `last` again, in a list
        [System.NonSerialized] public List<string> log = new List<string>();
        [System.NonSerialized] public Dictionary<int, int> stock = new Dictionary<int, int>();
        [System.NonSerialized] public HashSet<int> discovered = new HashSet<int>();
        public int ticks;

        [Local] public int asked;      // Plain C# writes it, and the view reads it
        [Local] public int answered;   // The view writes it from `asked`, and plain C# reads it
        [Local] public float shownFor; // The view's own count of the seconds it ran
        [Local] public int mine;       // Plain C#'s own: nothing the simulation runs reads or writes it
        [Local] public int hailed;     // Plain C# writes it, and a view written as Purr reads it (Hails.purr): no C# here does
        [Local] public int hailedBack; // ...and writes this one from it, which plain C# reads

        [Simulate]
        void Watch()
        {
            ticks += 1;
            if (ticks == 1) AddComponent(new Badge { rank = 3 });
            foreach (var launcher in FindAll<Launcher>()) watched = launcher;
            if (watched == null) return;
            last = new Sighting { at = new Vector3(ticks, 0, watched.fired), shots = watched.fired, alarm = watched.fired > 0 ? Alarm.Raised : Alarm.Quiet, of = watched };
            if (known.Count == 0) known.Add(watched);
            if (seen.Count == 0) seen.Add(last);
            seen[0] = last;
        }

        // The list grows and empties as it is told to, so a frame's own work is the same from one to the next
        // until a player asks (the project's tests measure a frame's allocations)
        [Command]
        public void Count(int from, int many, [Sender] PlayerID sender = default)
        {
            for (var i = 0; i < many; i++) counts.Add(from + i);
        }

        [Command]
        public void Forget([Sender] PlayerID sender = default) => counts.Clear();

        [Command]
        public void Trade(int item, int amount, string entry, [Sender] PlayerID sender = default)
        {
            if (item == 0)
            {
                log.Clear();
                stock.Clear();
                discovered.Clear();
                return;
            }
            log.Add(entry);
            if (amount > 0)
            {
                stock[item] = amount;
                discovered.Add(item);
            }
            else
            {
                stock.Remove(item);
                discovered.Remove(item);
            }
        }

        // This machine's alone, each frame: what plain C# asked, answered. A static view, the simulation's local code,
        // so plain C#'s write of `asked` is sent to it and its answer read back (a class's own [View] is plain C# on
        // its object, which reads the field as plain C# wrote it and sends nothing)
        [View, Native]
        static void Answer(Scout scout)
        {
            scout.answered = scout.asked * 2 + 1;
            scout.shownFor += Time.deltaTime;
        }
    }
}
