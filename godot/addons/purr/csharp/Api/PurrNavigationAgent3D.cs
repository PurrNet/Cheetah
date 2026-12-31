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
    /// stays as the match has it, with an error that says so.
    /// With <see cref="AvoidanceEnabled"/> ticked, agents go around each other: set the <see cref="Velocity"/> it wants every tick, and move
    /// the node by the one that <c>[On&lt;Events.VelocityComputed&gt;] void Safe(Events.VelocityComputed e)</c> is handed, which hits no other agent.
    /// </summary>
    [Icon("res://addons/purr/icons/PurrNavigationAgent3D.svg")]
    public partial class PurrNavigationAgent3D : Node
    {
        /// <summary>Its path changed: it was given somewhere to go, or strayed from the way there. In simulated code: <c>[On&lt;Events.PathChanged&gt;]</c>.</summary>
        [Signal] public delegate void PathChangedEventHandler();
        /// <summary>It came near enough to a corner of its path to go for the next: <c>details["position"]</c>, on the ground. In simulated code: <c>[On&lt;Events.WaypointReached&gt;]</c>.</summary>
        [Signal] public delegate void WaypointReachedEventHandler(Godot.Collections.Dictionary details);
        /// <summary>It came to where a <see cref="NavigationLink3D"/> on its path begins, and goes over it from here: <c>details["link_exit_position"]</c> is where that leads, and
        /// <c>details["owner"]</c> the link. In simulated code: <c>[On&lt;Events.LinkReached&gt;]</c>.</summary>
        [Signal] public delegate void LinkReachedEventHandler(Godot.Collections.Dictionary details);
        /// <summary>It came as near to its target as <see cref="TargetDesiredDistance"/>. In simulated code: <c>[On&lt;Events.TargetReached&gt;]</c>.</summary>
        [Signal] public delegate void TargetReachedEventHandler();
        /// <summary>It came to the target, or as near as can be walked. In simulated code: <c>[On&lt;Events.NavigationFinished&gt;]</c>.</summary>
        [Signal] public delegate void NavigationFinishedEventHandler();
        /// <summary>How to go this tick to hit no other agent, once simulated code has set <see cref="Velocity"/>. In simulated code,
        /// which moves the node by it in the same tick: <c>[On&lt;Events.VelocityComputed&gt;]</c>. This machine's own code hears it each frame.</summary>
        [Signal] public delegate void VelocityComputedEventHandler(Vector3 safeVelocity);

        // Each getter is one `return` of a field, whose initializer Godot's generator takes as the property's default: the
        // Inspector's and, for a node that leaves it, the build's

        /// <summary>How near it comes to a corner of its path before it goes for the next.</summary>
        [ExportGroup("Pathfinding")]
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

        /// <summary>Whether it goes around other agents, and they around it. Off, <see cref="VelocityComputed"/> has the velocity as it was wanted.</summary>
        [ExportGroup("Avoidance")]
        [Export] public bool AvoidanceEnabled
        {
            get { shownAvoids = Setting("avoids", avoids); return shownAvoids; }
            set { if (!Kept("set AvoidanceEnabled")) avoids = value; }
        }
        /// <summary>How tall it is: an agent above or below another doesn't go around it.</summary>
        [Export(PropertyHint.Range, "0.01,100,0.01,or_greater,suffix:m")] public float Height
        {
            get { shownHeight = Setting("height", height); return shownHeight; }
            set { if (!Kept("set Height")) height = value; }
        }
        /// <summary>How wide it is, from its middle: agents keep theirs clear of each other's. It's no wider for the NavigationMesh, which is baked for one size.</summary>
        [Export(PropertyHint.Range, "0.01,100,0.01,or_greater,suffix:m")] public float Radius
        {
            get { shownRadius = Setting("radius", radius); return shownRadius; }
            set { if (!Kept("set Radius")) radius = value; }
        }
        /// <summary>How far off it sees others.</summary>
        [Export(PropertyHint.Range, "0.1,10000,0.01,or_greater,suffix:m")] public float NeighborDistance
        {
            get { shownNeighborDistance = Setting("sight.range", neighborDistance); return shownNeighborDistance; }
            set { if (!Kept("set NeighborDistance")) neighborDistance = value; }
        }
        /// <summary>How many others it goes around at once, the nearest of them.</summary>
        [Export(PropertyHint.Range, "1,10000,1,or_greater")] public int MaxNeighbors
        {
            get { shownMaxNeighbors = Setting("sight.most", maxNeighbors); return shownMaxNeighbors; }
            set { if (!Kept("set MaxNeighbors")) maxNeighbors = value; }
        }
        /// <summary>How far ahead in time it looks at how others go. Longer, it turns earlier, and has fewer ways left in a crowd.</summary>
        [Export(PropertyHint.Range, "0,10,0.01,or_greater,suffix:s")] public float TimeHorizonAgents
        {
            get { shownHorizon = Setting("sight.horizon", horizon); return shownHorizon; }
            set { if (!Kept("set TimeHorizonAgents")) horizon = value; }
        }
        /// <summary>How far ahead in time it looks at the <see cref="NavigationObstacle3D"/>s that have corners. At 0, it goes along one only when it touches it.</summary>
        [Export(PropertyHint.Range, "0,10,0.01,or_greater,suffix:s")] public float TimeHorizonObstacles
        {
            get { shownObstacles = Setting("sight.obstacles", obstacles); return shownObstacles; }
            set { if (!Kept("set TimeHorizonObstacles")) obstacles = value; }
        }
        /// <summary>The fastest it goes to get around others.</summary>
        [Export(PropertyHint.Range, "0.01,10000,0.01,or_greater,suffix:m/s")] public float MaxSpeed
        {
            get { shownMaxSpeed = Setting("maxSpeed", maxSpeed); return shownMaxSpeed; }
            set { if (!Kept("set MaxSpeed")) maxSpeed = value; }
        }
        /// <summary>Whether it goes around others in all three directions, as what flies does. Agents that do and those that don't take no notice of each other.</summary>
        [Export] public bool Use3DAvoidance
        {
            get { shownVolume = Setting("volume", volume); return shownVolume; }
            set { if (!Kept("set Use3DAvoidance")) volume = value; }
        }
        /// <summary>Whether <see cref="VelocityComputed"/> goes up and down as <see cref="Velocity"/> does, without <see cref="Use3DAvoidance"/>. Off, it stays level.</summary>
        [Export] public bool KeepYVelocity
        {
            get { shownKeepsHeight = Setting("keepsHeight", keepsHeight); return shownKeepsHeight; }
            set { if (!Kept("set KeepYVelocity")) keepsHeight = value; }
        }
        /// <summary>The avoidance layers it's on: those whose <see cref="AvoidanceMask"/> has one of them go around it.</summary>
        [Export(PropertyHint.LayersAvoidance)] public uint AvoidanceLayers
        {
            get { shownAvoidanceLayers = Setting("layers", avoidanceLayers); return shownAvoidanceLayers; }
            set { if (!Kept("set AvoidanceLayers")) avoidanceLayers = value; }
        }
        /// <summary>The avoidance layers of the agents it goes around.</summary>
        [Export(PropertyHint.LayersAvoidance)] public uint AvoidanceMask
        {
            get { shownAvoidanceMask = Setting("sight.mask", avoidanceMask); return shownAvoidanceMask; }
            set { if (!Kept("set AvoidanceMask")) avoidanceMask = value; }
        }
        /// <summary>How much it matters, from 0 to 1: it goes around those that matter as much or more, and not around those that matter less.</summary>
        [Export(PropertyHint.Range, "0,1,0.01")] public float AvoidancePriority
        {
            get { shownPriority = Setting("priority", priority); return shownPriority; }
            set { if (!Kept("set AvoidancePriority")) priority = value; }
        }

        bool avoids, volume, keepsHeight = true;
        bool shownAvoids = false, shownVolume = false, shownKeepsHeight = true;
        float height = 1f, radius = 0.5f, neighborDistance = 50f, horizon = 1f, maxSpeed = 10f, priority = 1f;
        float obstacles, shownObstacles = 0f;
        float shownHeight = 1f, shownRadius = 0.5f, shownNeighborDistance = 50f, shownHorizon = 1f, shownMaxSpeed = 10f, shownPriority = 1f;
        int maxNeighbors = 10, shownMaxNeighbors = 10;
        uint avoidanceLayers = 1, avoidanceMask = 1, shownAvoidanceLayers = 1, shownAvoidanceMask = 1;

        /// <summary>The velocity it wants, until it's set again. Simulated code sets it, and moves the node in what
        /// <c>[On&lt;Events.VelocityComputed&gt;]</c> runs.</summary>
        public Vector3 Velocity
        {
            get => Shown()?.Call(Names.Wanted, this).AsVector3() ?? Vector3.Zero;
            set => Only("set Velocity");
        }

        /// <summary>Where it's going. Simulated code sets it, and the path there is found as it's next asked.</summary>
        public Vector3 TargetPosition
        {
            get => Shown()?.Call(Names.Target, this).AsVector3() ?? Vector3.Zero;
            set => Only("set TargetPosition");
        }

        // The runner tells each what to emit
        public PurrNavigationAgent3D() => AddToGroup(Names.All);

        // The names of runtime/agent_shown.gd's functions
        static class Names
        {
            internal static readonly NodePath Runner = "/root/Purr";
            internal static readonly StringName All = "_purr_agents", Agents = "_agents", Wanted = "wanted", Setting = "setting", Layers = "layers", Target = "target", Place = "place",
                Finished = "finished", Reachable = "reachable", Reached = "reached", Distance = "distance", Path = "path", Index = "index", Kept = "kept";
        }

        // What the match shows, which the runner reads for GDScript's PurrNavigationAgent3D and this one: null with no runner,
        // or outside the tree
        GodotObject Shown() => IsInsideTree() ? GetNodeOrNull(Names.Runner)?.Get(Names.Agents).AsGodotObject() : null;

        float Setting(string field, float own) => Shown()?.Call(Names.Setting, this, field, own).AsSingle() ?? own;
        bool Setting(string field, bool own) => Shown()?.Call(Names.Setting, this, field, own).AsBool() ?? own;
        int Setting(string field, int own) => Shown()?.Call(Names.Setting, this, field, own).AsInt32() ?? own;
        uint Setting(string field, uint own) => unchecked((uint?)Shown()?.Call(Names.Setting, this, field, own).AsInt64()) ?? own;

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

        /// <summary>Tells the others how it goes already, which they go around in this tick: after a teleport, or where other code
        /// moves the node. For simulated code.</summary>
        public void SetVelocityForced(Vector3 velocity) => Only("call SetVelocityForced");

        /// <summary>Whether it's on an avoidance layer, from 1 to 32.</summary>
        public bool GetAvoidanceLayerValue(int layerNumber) => (AvoidanceLayers & (1u << (layerNumber - 1))) != 0;
        /// <summary>Puts it on an avoidance layer, from 1 to 32, or takes it off.</summary>
        public void SetAvoidanceLayerValue(int layerNumber, bool value) =>
            AvoidanceLayers = value ? AvoidanceLayers | (1u << (layerNumber - 1)) : AvoidanceLayers & ~(1u << (layerNumber - 1));
        /// <summary>Whether it goes around the agents on an avoidance layer, from 1 to 32.</summary>
        public bool GetAvoidanceMaskValue(int maskNumber) => (AvoidanceMask & (1u << (maskNumber - 1))) != 0;
        /// <summary>Has it go around the agents on an avoidance layer, from 1 to 32, or not.</summary>
        public void SetAvoidanceMaskValue(int maskNumber, bool value) =>
            AvoidanceMask = value ? AvoidanceMask | (1u << (maskNumber - 1)) : AvoidanceMask & ~(1u << (maskNumber - 1));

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
