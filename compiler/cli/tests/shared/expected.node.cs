#pragma warning disable
namespace PurrNet.Cheetah.Game.Duel
{
    /// <summary>
    /// Who fights
    /// <para>The node of Purr's component Duel.Fighter, declared in Duel.purr.</para>
    /// </summary>
    [global::Godot.GlobalClass, global::Godot.Icon("res://addons/purr/icons/SimulatedComponent.svg"), global::PurrNet.Cheetah.PurrNode("Duel.Fighter")]
    public partial class DuelFighter : global::PurrNet.Cheetah.SimulatedComponent
    {
        [global::Godot.Export] public int health = 100;
        [global::Godot.Export] public global::PurrNet.Cheetah.Game.Duel.Team team = global::PurrNet.Cheetah.Game.Duel.Team.Blue;
        public global::PurrNet.Cheetah.Game.Duel.Stats stats = new global::PurrNet.Cheetah.Game.Duel.Stats { armor = 2f, inner = new global::PurrNet.Cheetah.Game.Duel.Inner { small = 6 } };
        [global::Godot.ExportGroup("Stats", "stats__")]
        [global::Godot.Export] public float stats__armor { get { _stats__armor = stats.armor; return _stats__armor; } set { stats.armor = value; } }
        private float _stats__armor = 2f;
        [global::Godot.ExportSubgroup("Inner", "stats__inner__")]
        [global::Godot.Export] public int stats__inner__small { get { _stats__inner__small = stats.inner.small; return _stats__inner__small; } set { stats.inner.small = value; } }
        private int _stats__inner__small = 6;
        public global::PurrNet.Cheetah.Entity target;
        [global::Godot.Export] public global::Godot.Node target_;
        public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Entity> seen = new();
        [global::Godot.Export] public global::Godot.Collections.Array<global::Godot.Node> seen_ = new();
        public global::System.Collections.Generic.Dictionary<global::PurrNet.Cheetah.Game.Duel.Team, int> worth = new();
        [global::Godot.Export] public global::Godot.Collections.Dictionary<global::PurrNet.Cheetah.Game.Duel.Team, int> worth_ { get { return _worth_; } set { _worth_ = value ?? new(); worth = global::PurrNet.Cheetah.PurrInspector.Taken<global::System.Collections.Generic.Dictionary<global::PurrNet.Cheetah.Game.Duel.Team, int>>(global::Godot.Variant.From(_worth_)); } }
        private global::Godot.Collections.Dictionary<global::PurrNet.Cheetah.Game.Duel.Team, int> _worth_ = new();
        public global::PurrNet.Cheetah.PlayerID captain;
        [global::Godot.Export] public int captain_ { get { _captain_ = (int)captain.Id; return _captain_; } set { captain = new global::PurrNet.Cheetah.PlayerID((ulong)value); } }
        private int _captain_;
        [global::Godot.Export] public global::Godot.Color tint = new global::Godot.Color(1f, 0.5f, 0f, 1f);
        [global::Godot.Export] public string said = "hi \"you\"";
        [global::Godot.Export] public global::Godot.Vector3 place = new global::Godot.Vector3(1f, 2f, 3f);
        [global::Godot.Export] public long big = 5000000000;
        [global::System.Obsolete("Duel.Fighter: Godot's nodes have 'name' for themselves. Rename the field.", true)] public object name => null;
        /// <summary>
        /// <para>The Inspector has none of it: simulated code sets it.</para>
        /// </summary>
        public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Game.Duel.Stats> rounds = new();
    }
}
