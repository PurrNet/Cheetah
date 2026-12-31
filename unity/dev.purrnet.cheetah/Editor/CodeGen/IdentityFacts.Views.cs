// What the lowering wrote of a simulated class's [View] and [On<T>, Local] methods (`"views"` in
// <assembly>.identities.json): plain C# on its object, which the runtime calls, and what each takes. Read of this
// assembly's classes alone.

using System.Collections.Generic;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityFacts
    {
        public sealed class View
        {
            public string Method;  // The C# method
            public bool Heard;     // An [On<T>, Local], called as this machine hears its event; else a [View], every frame
            public bool Changed;   // An [OnChanged(nameof(field)), Local], called as this machine hears Changed<Owner.field>
            public string Event;   // ...its event, as metadata names it (Arena.Hit, PurrNet.Cheetah.PlayerJoined, or Changed<Owner.field>)
            public bool Verified;  // ...heard once the server confirmed the tick
            // What each parameter is handed, in order: "event", "component" (a struct the entity has), "singleton",
            // "identity" (another class on its object), "own" (its PurrRigidbody, PurrRigidbody2D, PurrWheelCollider, PurrCar,
            // PurrCharacterController, PurrCharacterController2D, PurrNavMeshAgent, NavMeshObstacle, NavMeshLink, Tilemap, Grid or PurrAnimator), "entity"; a component or a singleton "verified " where it is the server's confirmed value ([Verified]);
            // each "in " where it is taken `in`
            public readonly List<string> Takes = new List<string>();
            public int Pass; // A [View]'s plain pass: 0 the first, after the frame's own native views
            public readonly List<string> After = new List<string>(); // ...the plain views it comes after, "Class.Method" by metadata
            public int Line;
        }

        public sealed partial class Identity
        {
            public readonly List<View> Views = new List<View>(); // None for a class with none
        }

        void AddViews(Identity identity, Dictionary<string, object> said)
        {
            foreach (var v in List(said, "views"))
            {
                if (!(v is Dictionary<string, object> view)) continue;
                var kind = Text(view, "kind");
                var found = new View
                {
                    Method = Text(view, "method"), Heard = kind == "heard", Changed = kind == "changed", Event = Text(view, "event"),
                    Verified = view.TryGetValue("verified", out var verified) && verified is bool yes && yes, Line = Whole(view, "line"),
                    Pass = Whole(view, "pass"),
                };
                foreach (var a in List(view, "after")) if (a is string name) found.After.Add(name);
                if (found.Method == null || (kind != "heard" && kind != "changed" && kind != "view") || ((found.Heard || found.Changed) && found.Event == null))
                    throw new System.FormatException($"the identities file has a view of `{identity.Class}` with no method or event, or of unknown kind `{kind}`");
                foreach (var takes in List(view, "takes"))
                {
                    if (takes is string what) found.Takes.Add(what);
                }
                identity.Views.Add(found);
            }
        }

        // A static [View] (`"staticViews"`, the file's own key): plain C# the runtime calls once a frame, or, `Each`, once
        // for each entity that has what it names: "component", "identity", "own", "entity" (each "in " where taken
        // `in`), "singleton" ("in ", or "ref " for this machine's, written back), a component or a singleton "verified "
        // where it is the server's confirmed value ([Verified], never `ref`), filtered by `With` and `Without` (by
        // metadata name, a component or a simulated class) and `Owned` (whether this machine owns it; null: either)
        public sealed class StaticView
        {
            public string Class;   // Its class, as metadata names it
            public string Method;
            public readonly List<string> Takes = new List<string>();
            public bool Each;
            public bool? Owned;
            public readonly List<string> With = new List<string>(), Without = new List<string>();
            public int Pass;                                          // Its plain pass, as a class's [View]'s
            public readonly List<string> After = new List<string>(); // ...and the plain views it comes after
            public int Line;
        }

        // How many native passes past the frame's own the game has ([View, Native] after a plain [View]), which the
        // runtime asks for after the plain passes before them: the file's `"nativePasses"`, 0 where it has none
        public int NativePasses;

        static readonly HashSet<string> StaticTakes = new HashSet<string>
        {
            "component", "in component", "identity", "in identity", "own", "in own", "entity", "in entity",
            "singleton", "in singleton", "ref singleton",
            "verified component", "in verified component", "verified singleton", "in verified singleton",
        };

        public readonly List<StaticView> StaticViews = new List<StaticView>();

        // A static [ViewCall] (`"viewCalls"`, the file's own key): plain C# a call in simulated code plays on each
        // machine. The number its calls send (`Id`), which the class's generated part holds in the constant `Constant`
        // and plays through its `Purr__Called`, and how many values a call hands it
        public sealed class ViewCall
        {
            public string Class;   // Its class, as metadata names it
            public string Method, Constant;
            public int Id, Values, Line;
        }

        public readonly List<ViewCall> ViewCalls = new List<ViewCall>();

        void AddStaticViews(Dictionary<string, object> file)
        {
            NativePasses = Whole(file, "nativePasses");
            foreach (var v in List(file, "staticViews"))
            {
                if (!(v is Dictionary<string, object> view)) continue;
                var found = new StaticView
                {
                    Class = Text(view, "class"), Method = Text(view, "method"), Line = Whole(view, "line"),
                    Each = view.TryGetValue("each", out var each) && each is bool yes && yes,
                    Owned = view.TryGetValue("owned", out var owned) && owned is bool mine ? mine : (bool?)null,
                    Pass = Whole(view, "pass"),
                };
                foreach (var a in List(view, "after")) if (a is string name) found.After.Add(name);
                if (found.Class == null || found.Method == null)
                    throw new System.FormatException("the identities file has a static view with no class or method");
                foreach (var takes in List(view, "takes"))
                {
                    if (!(takes is string what) || !StaticTakes.Contains(what))
                        throw new System.FormatException($"the identities file says the static view `{found.Class}.{found.Method}` takes `{takes}`, which this package doesn't know. Update the package");
                    found.Takes.Add(what);
                }
                foreach (var t in List(view, "with")) if (t is string name) found.With.Add(name);
                foreach (var t in List(view, "without")) if (t is string name) found.Without.Add(name);
                StaticViews.Add(found);
            }
            foreach (var c in List(file, "viewCalls"))
            {
                if (!(c is Dictionary<string, object> call)) continue;
                var found = new ViewCall
                {
                    Class = Text(call, "class"), Method = Text(call, "method"), Constant = Text(call, "constant"),
                    Id = Whole(call, "id"), Values = List(call, "values").Count, Line = Whole(call, "line"),
                };
                if (found.Class == null || found.Method == null || found.Constant == null || found.Id == 0)
                    throw new System.FormatException("the identities file has a static [ViewCall] with no class, method, constant or id");
                ViewCalls.Add(found);
            }
        }
    }
}
