using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Tells a node of the match the way over the scene's <see cref="NavigationRegion3D"/>s, the same on every machine, as
    /// Godot's <see cref="NavigationAgent3D"/> does: it gives the next point to go to, and the node's own code moves it there.
    /// Add a <see cref="Node"/> under a simulated node and attach <c>addons/purr/csharp/PurrNavigationAgent3D.cs</c> to it. In simulated code, take it as a parameter
    /// (<c>[Simulate] void Chase(PurrNavigationAgent3D agent)</c>) or keep it in a field (<c>agent =
    /// GetNode&lt;PurrNavigationAgent3D&gt;("PurrNavigationAgent3D");</c>). Set its <see cref="TargetPosition"/>, and move to
    /// <see cref="GetNextPathPosition"/> until <see cref="IsNavigationFinished"/>.
    /// This machine's own code (<c>_Process</c>, a <c>[View]</c>) reads what the match shows this frame. What it would change
    /// stays as the match has it, with an error that says so. Agents walk through each other.
    /// </summary>
    [Icon("res://addons/purr/icons/PurrNavigationAgent3D.svg")]
    public partial class PurrNavigationAgent3D : Node
    {
        /// <summary>Its path changed: it was given somewhere to go, or strayed from the way there. In simulated code: <c>[On&lt;Events.PathChanged&gt;]</c>.</summary>
        [Signal] public delegate void PathChangedEventHandler();
        /// <summary>It came near enough to a corner of its path to go for the next. In simulated code: <c>[On&lt;Events.WaypointReached&gt;]</c>.</summary>
        [Signal] public delegate void WaypointReachedEventHandler(Vector3 position);
        /// <summary>It came as near to its target as <see cref="TargetDesiredDistance"/>. In simulated code: <c>[On&lt;Events.TargetReached&gt;]</c>.</summary>
        [Signal] public delegate void TargetReachedEventHandler();
        /// <summary>It came to the target, or as near as can be walked. In simulated code: <c>[On&lt;Events.NavigationFinished&gt;]</c>.</summary>
        [Signal] public delegate void NavigationFinishedEventHandler();

        // Each getter is one `return` of a field, whose initializer Godot's generator takes as the property's default: the
        // Inspector's and, for a node that leaves it, the build's

        /// <summary>How near it comes to a corner of its path before it goes for the next.</summary>
        [Export(PropertyHint.Range, "0.1,100,0.01,or_greater,suffix:m")] public float PathDesiredDistance
        {
            get { shownPathDesired = Setting("pathDesired", pathDesired); return shownPathDesired; }
            set { if (!Kept("set PathDesiredDistance")) pathDesired = value; }
        }
        /// <summary>How near it comes to its target to have reached it.</summary>
        [Export(PropertyHint.Range, "0.1,100,0.01,or_greater,suffix:m")] public float TargetDesiredDistance
        {
            get { shownTargetDesired = Setting("targetDesired", targetDesired); return shownTargetDesired; }
            set { if (!Kept("set TargetDesiredDistance")) targetDesired = value; }
        }
        /// <summary>How much lower than its path the node goes: <see cref="GetNextPathPosition"/> is that far under it.</summary>
        [Export(PropertyHint.Range, "-100,100,0.01,or_greater,or_less,suffix:m")] public float PathHeightOffset
        {
            get { shownHeightOffset = Setting("heightOffset", heightOffset); return shownHeightOffset; }
            set { if (!Kept("set PathHeightOffset")) heightOffset = value; }
        }
        /// <summary>This far off its path it looks for another.</summary>
        [Export(PropertyHint.Range, "0.01,100,0.01,or_greater,suffix:m")] public float PathMaxDistance
        {
            get { shownMaxDistance = Setting("maxDistance", maxDistance); return shownMaxDistance; }
            set { if (!Kept("set PathMaxDistance")) maxDistance = value; }
        }
        /// <summary>The navigation layers it walks: those of the <see cref="NavigationRegion3D"/>s.</summary>
        [Export(PropertyHint.Layers3DNavigation)] public uint NavigationLayers
        {
            get { shownLayers = Shown()?.Call(Names.Layers, this, layers).AsUInt32() ?? layers; return shownLayers; }
            set { if (!Kept("set NavigationLayers")) layers = value; }
        }

        float pathDesired = 1f, targetDesired = 1f, heightOffset, maxDistance = 5f;
        float shownPathDesired = 1f, shownTargetDesired = 1f, shownHeightOffset = 0f, shownMaxDistance = 5f;
        uint layers = 1, shownLayers = 1;

        /// <summary>Where it's going. Simulated code sets it, and the path there is found as it's next asked.</summary>
        public Vector3 TargetPosition
        {
            get => Shown()?.Call(Names.Target, this).AsVector3() ?? Vector3.Zero;
            set => Only("set TargetPosition");
        }

        // The names of runtime/agent_shown.gd's functions
        static class Names
        {
            internal static readonly NodePath Runner = "/root/Purr";
            internal static readonly StringName Agents = "_agents", Setting = "setting", Layers = "layers", Target = "target", Place = "place",
                Finished = "finished", Reachable = "reachable", Reached = "reached", Distance = "distance", Path = "path", Index = "index", Kept = "kept";
        }

        // What the match shows, which the runner reads for GDScript's PurrNavigationAgent3D and this one: null with no runner,
        // or outside the tree
        GodotObject Shown() => IsInsideTree() ? GetNodeOrNull(Names.Runner)?.Get(Names.Agents).AsGodotObject() : null;

        float Setting(string field, float own) => Shown()?.Call(Names.Setting, this, field, own).AsSingle() ?? own;

        // Whether the match has this agent, so that a change by plain C# is left undone, and said
        bool Kept(string change) =>
            Shown()?.Call(Names.Kept, this, change, "Change it in a [Simulate] method, and use a [Command] to ask for it from here.").AsBool() ?? false;

        // The same of what simulated code alone does, whether the match has it or not
        void Only(string change)
        {
            if (!Kept(change))
                GD.PushError($"Purr: this machine's code can't {change} on a PurrNavigationAgent3D, whose way the match finds. Do it in simulated code: a [Simulate], [On<T>] or [Command] method of the node above it.");
        }

        /// <summary>Whether it walks a navigation layer, from 1 to 32.</summary>
        public bool GetNavigationLayerValue(int layerNumber) => (NavigationLayers & (1u << (layerNumber - 1))) != 0;
        /// <summary>Has it walk a navigation layer, from 1 to 32, or not.</summary>
        public void SetNavigationLayerValue(int layerNumber, bool value) =>
            NavigationLayers = value ? NavigationLayers | (1u << (layerNumber - 1)) : NavigationLayers & ~(1u << (layerNumber - 1));

        /// <summary>The place to go to next: the corner of its path it's on its way to. Where the node is, with nowhere to go.</summary>
        public Vector3 GetNextPathPosition() => Shown()?.Call(Names.Place, this, false).AsVector3() ?? Vector3.Zero;
        /// <summary>Whether it's done: at its target, at the end of its path, or with nowhere to go.</summary>
        public bool IsNavigationFinished() => Shown()?.Call(Names.Finished, this).AsBool() ?? true;
        /// <summary>Whether its path comes as near to its target as <see cref="TargetDesiredDistance"/>.</summary>
        public bool IsTargetReachable() => Shown()?.Call(Names.Reachable, this).AsBool() ?? false;
        /// <summary>Whether it came to its target since that was set.</summary>
        public bool IsTargetReached() => Shown()?.Call(Names.Reached, this).AsBool() ?? false;
        /// <summary>How far its target is from the node, straight.</summary>
        public float DistanceToTarget() => Shown()?.Call(Names.Distance, this).AsSingle() ?? 0f;
        /// <summary>Where its path ends.</summary>
        public Vector3 GetFinalPosition() => Shown()?.Call(Names.Place, this, true).AsVector3() ?? Vector3.Zero;
        /// <summary>Every corner of its path, those it passed too.</summary>
        public Vector3[] GetCurrentNavigationPath() => Shown()?.Call(Names.Path, this).AsVector3Array() ?? System.Array.Empty<Vector3>();
        /// <summary>Which corner of its path it's on its way to.</summary>
        public int GetCurrentNavigationPathIndex() => Shown()?.Call(Names.Index, this).AsInt32() ?? 0;
    }
}
