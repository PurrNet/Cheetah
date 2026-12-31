namespace PurrNet.Cheetah.Unity
{
    // Unity's objects that are off. Where the game's simulated C# turns an
    // object off, the schema has UnityEngine.InactiveSelf, the component an entity has while its object's own flag is
    // off (`activeSelf` false), and a shown GameObject's own flag is what its entity's is, on every machine: turned off
    // and on as the simulation turns it, once placed, written only where it differs. Unity's hierarchy does the rest,
    // as the entities under it are under its GameObject. A GameObject first shown for an entity that is off is not
    // woken, so its scripts' Awake and OnEnable run as the entity is first turned on, as Unity's do. Where the game
    // turns nothing off, the schema has no such component and none of this runs.
    public sealed unsafe partial class PurrRunner
    {
        // The schema's UnityEngine.InactiveSelf, read from the match from its binding on; -1 where it has none
        int inactiveSelfType = -1;

        void ActiveBound()
        {
            inactiveSelfType = schema?.TypeIndex("UnityEngine.InactiveSelf") ?? -1;
            if (inactiveSelfType >= 0) asked[ownerOf[inactiveSelfType]] = true;
            activeAll = true; // What was turned while the schema had none is not listed
            activeTurned.Clear();
        }

        // Whether the packet's entity at `row` is off: its own flag
        bool EntityOff(int row)
        {
            return inactiveSelfType >= 0 && row >= 0 && Row(inactiveSelfType, row) >= 0;
        }

        // The shown GameObjects Unity said were turned on or off since each was last looked at (PurrEntity.OnEnable,
        // OnDisable: its own flag, or an object above it), and those still asleep: each has its ActiveAsked set, and
        // is looked at by the next pass. `activeAll`: the next pass goes through every object (the first, and after
        // the schema's types are bound)
        readonly System.Collections.Generic.List<PurrEntity> activeTurned = new System.Collections.Generic.List<PurrEntity>();
        readonly System.Collections.Generic.List<PurrEntity> activeLooked = new System.Collections.Generic.List<PurrEntity>();
        bool activeAll = true;
        Kept offKept; // Which entities were off, as ActivePlaced last went through them

        internal void ActiveTurned(PurrEntity view)
        {
            if (inactiveSelfType >= 0 && !view.ActiveAsked) activeTurned.Add(view);
            view.ActiveAsked = true;
        }

        // Each shown GameObject on or off as its entity is. Unity is asked only of an object whose entity's flag isn't
        // what it last was, and of one Unity said was turned since; and no object is looked at in a frame with the
        // last frame's entities, the same ones off, and nothing turned (`same`: the frame's entities are the last
        // frame's, each shown by the object that showed it). Where the objects are known from the last frame (`same`,
        // or `carried`: each from the row it showed, PurrRunner.Carry.cs), the ones looked at are those whose entity
        // was off or is, those bound to an entity this frame and those Unity said were turned; any other frame goes
        // through them all.
        void ActivePlaced(int count, bool same, bool carried)
        {
            if (inactiveSelfType < 0) return;
            var n = packet.Rows((uint)inactiveSelfType, out _, out var off, out _);
            var sameOff = offKept.Is((byte*)off, (long)n * 4);
            if (same && sameOff && !activeAll && activeTurned.Count == 0) return;
            ActiveLooks++;
            if (activeAll || !(same || carried))
            {
                activeAll = false;
                activeTurned.Clear();
                for (var i = 0; i < count; i++)
                {
                    var view = byRow[i];
                    if (view != null) Look(view, i);
                }
            }
            else
            {
                activeLooked.Clear();
                activeLooked.AddRange(activeTurned);
                activeTurned.Clear();
                // (A carried frame's rows moved: the same numbers can be other entities)
                if (!sameOff || !same)
                {
                    var were = (uint*)offKept.At;
                    var m = (int)(System.Math.Max(offKept.Held, 0) / 4);
                    for (var k = 0; k < m; k++)
                    {
                        var i = same ? (int)were[k] : Now(were[k]);
                        if ((uint)i >= (uint)count) continue;
                        var view = byRow[i];
                        if (view != null) Look(view, i);
                    }
                    for (var k = 0; k < n; k++)
                    {
                        if (off[k] >= (uint)count) continue;
                        var view = byRow[off[k]];
                        if (view != null) Look(view, (int)off[k]);
                    }
                }
                for (var k = 0; k < came.Count; k++)
                {
                    var view = came[k];
                    if ((uint)view.Row < (uint)count && ReferenceEquals(byRow[view.Row], view)) Look(view, view.Row);
                }
                for (var k = 0; k < activeLooked.Count; k++)
                {
                    var view = activeLooked[k];
                    if (ReferenceEquals(view.runner, this) && (uint)view.Row < (uint)count && ReferenceEquals(byRow[view.Row], view)) Look(view, view.Row);
                    else view.ActiveAsked = false; // Let go, or destroyed: looked at as it is next bound to an entity
                }
                activeLooked.Clear();
            }
            offKept.Keep((byte*)off, (long)n * 4);
        }

        // One shown GameObject on or off as its entity, at `row`, is
        void Look(PurrEntity view, int row)
        {
            if (view.Waking)
            {
                // Still asleep: looked at again once it is woken, or let go
                view.ActiveAsked = true;
                activeTurned.Add(view);
                return;
            }
            var on = Row(inactiveSelfType, row) < 0;
            var turned = view.ActiveKnown && view.ActiveWas == on; // The entity's flag stayed since the last frame
            if (view.Plain) turned |= !view.ActiveKnown && on;     // (or, a plain GameObject's, since its file)
            if (turned && !view.ActiveAsked) return;               // ...and nothing turned its object
            view.ActiveAsked = false;
            view.ActiveKnown = true;
            view.ActiveWas = on;
            if (view.Plain && turned) return; // Unity's side's to turn, until the match does (PurrRunner.Plain.cs)
            var shown = view.gameObject;
            if (shown.activeSelf == on) return;
            if (turned) TurnedBack(shown, on);
            shown.SetActive(on);
        }

        // An entity's GameObject turned on or off by code outside the simulation (a [View], a `View(...)`, plain C#),
        // which the runner turns back to its entity's flag: said once a name, so a prefab's many copies say it once
        System.Collections.Generic.HashSet<string> turnedSaid;

        void TurnedBack(global::UnityEngine.GameObject shown, bool on)
        {
            turnedSaid ??= new System.Collections.Generic.HashSet<string>();
            if (!turnedSaid.Add(shown.name)) return;
            global::UnityEngine.Debug.LogWarning(
                $"Purr: {shown.name} was turned {(on ? "off" : "on")} outside simulated code, so the match turned it back {(on ? "on" : "off")}. " +
                "Call gameObject.SetActive in a [Simulate], [On<T>] or [Command] method. To hide it on this machine only, turn off a child object that isn't an entity.", shown);
        }
    }
}
