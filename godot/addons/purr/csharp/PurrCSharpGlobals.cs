// What the runner's GDScript asks of the game's C# that is no node's (runtime/purr_runner.gd, _csharp_globals): an
// event of the match no entity is named in, a static [ViewCall], and the statics the match keeps. Compiled into the
// game's own assembly, as a script of its project, so the runner can load it by its path; a game with no simulated
// C# node alive hears them all the same.
using Godot;
using System.Reflection;

namespace PurrNet.Cheetah
{
    public partial class PurrCSharpGlobals : RefCounted
    {
        // A collection just before quit can leave GodotObject finalizers queued behind thousands
        // of Variant wrappers. Finish them while Godot's native bindings are still alive.
        private void _PurrDrainFinalizers() => System.GC.WaitForPendingFinalizers();

#if GODOT && DEBUG
#nullable enable
        LocalCommands? console;
        LocalCommands ConsoleCommands => console ??= new LocalCommands();
        public string[] _PurrLocalCommands() => ConsoleCommands.Signatures.ToArray();
        public string _PurrInvokeLocal(string request) => ConsoleCommands.Invoke(request);
#nullable restore
#endif

        // Scene inspection never enters the tree. A readonly HUD field can own a control
        // that Godot doesn't list as a script property. Read fields without invoking getters.
        private Godot.Collections.Array<Node> _PurrBuildControls(Node node)
        {
            var controls = new Godot.Collections.Array<Node>();
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.DeclaredOnly |
                                       BindingFlags.Public | BindingFlags.NonPublic;
            for (var type = node.GetType(); type != null && type.Assembly == typeof(PurrCSharpGlobals).Assembly;
                 type = type.BaseType)
                foreach (var field in type.GetFields(flags))
                    if (typeof(Control).IsAssignableFrom(field.FieldType) &&
                        field.GetValue(node) is Control control && GodotObject.IsInstanceValid(control))
                        controls.Add(control);
            return controls;
        }

        public void _PurrDispatchGlobalEvent(string eventName, Godot.Collections.Dictionary fields, bool predicted, bool verified)
            => PurrGlobals.DispatchGlobalEvent(eventName, fields, predicted, verified);

        public void _PurrDispatchMatchEvent(string eventName, Godot.Collections.Dictionary fields, bool predicted, bool verified)
            => PurrGlobals.DispatchMatchEvent(eventName, fields, predicted, verified);

        public void _PurrSyncStatics(Godot.Collections.Dictionary singletons)
            => PurrGlobals.SyncStatics(singletons);

        readonly PurrGlobals presentation = new PurrGlobals();

        private bool _PurrRegisterSlot(int slot, Node node, long birth, long lineage,
            Godot.Collections.Dictionary compMap, Godot.Collections.Array compNodes)
            => presentation.RegisterSlot(slot, node, birth, lineage, compMap, compNodes);

        private void _PurrUnregisterSlot(int slot) => presentation.UnregisterSlot(slot);

        private void _PurrClearLeaving() => presentation.ClearLeaving();

        private void _PurrClearSlots() => presentation.ClearSlots();

        private void _PurrBindFields(Godot.Collections.Array names) => presentation.BindFields(names);

        private void _PurrApplyFields(Godot.Collections.Array changes) => presentation.ApplyFields(changes);

        private void _PurrHear(Godot.Collections.Array heard) => presentation.Hear(heard);

        private void _PurrFound(int[] slots) => presentation.Found(slots);

        private void _PurrLoseFound() => PurrGlobals.LoseFound();

        private void _PurrLoseTypes() => PurrGlobals.LoseTypes();

        private void _PurrDispatchAllViews() => presentation.DispatchAllViews();
    }
}
