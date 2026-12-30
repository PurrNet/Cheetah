// Between the game's C# (PurrNet.Cheetah.Api, which game code compiles against) and the runtime, which doesn't reference it (its
// own code is in namespace PurrNet.Cheetah, where the API's Time, Debug and the rest would be the names it means by Unity's).

namespace PurrNet.Cheetah.Unity
{
    public static class PurrCSharpRuntime
    {
        // A command called from plain C# (the generated PurrCommands.X(...), through PurrNet.Cheetah.Commands.Submit) goes to the
        // running match, as a script's PurrRunner.SendCommand: to the entity given, or the match with none
        [global::UnityEngine.RuntimeInitializeOnLoadMethod(global::UnityEngine.RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            Commands.Sink = Submit;
            // Unity calls this on its main thread, as a program starts playing
            mainThread = global::System.Threading.Thread.CurrentThread.ManagedThreadId;
            PlainCSharp.Requests = Ask;
            PurrRunner.Connected = () => Each(PlainCSharp.Connected, handler => handler());
            PurrRunner.Disconnected = (reason, message) => Each(PlainCSharp.Disconnected, handler => handler((DisconnectReason)reason, message));
            PurrRunner.RoomChanged = room => Each(PlainCSharp.RoomChanged, handler => handler(room));
            PurrRunner.PlayerJoined = player => Each(PlainCSharp.PlayerJoined, handler => handler(player));
            PurrRunner.PlayerLeft = player => Each(PlainCSharp.PlayerLeft, handler => handler(player));
            PurrRunner.HostChanged = here => Each(PlainCSharp.HostChanged, handler => handler(here));
            PurrRunner.PlayEnds = false;
            PurrRunner.SessionPlayers.Clear(); // An editor that keeps its domain keeps statics
            PlainCSharp.Players = PurrRunner.SessionPlayers;
            PurrTold<Session>.Tell = (runner, session) =>
            {
                session.room = runner.room;
                session.region = runner.roomRegion;
                return session;
            };
            global::UnityEngine.Application.quitting -= Forget; // Also as Play stops in the editor
            global::UnityEngine.Application.quitting += Forget;
        }

        static void Forget()
        {
            PurrRunner.PlayEnds = true;
            PlainCSharp.ForgetHandlers();
        }

        // An event of Session's: every handler hears it, whatever one before it throws
        static void Each<T>(T handlers, global::System.Action<T> tell) where T : global::System.Delegate
        {
            if (handlers == null) return;
            foreach (var handler in handlers.GetInvocationList())
            {
                try
                {
                    tell((T)handler);
                }
                catch (global::System.Exception e)
                {
                    global::UnityEngine.Debug.LogException(e, handler.Target as global::UnityEngine.Object);
                }
            }
        }

        static int mainThread;

        // Session.Open() and the rest, called from plain C# (PurrNet.Cheetah.PlainCSharp.Ask): to the running game,
        // which does it at its frame's turn (PurrRunner.Ask says when that is). Refused in words, as an exception at
        // the call, where nothing could take it: on a thread that isn't Unity's main one, where the runner's list
        // and the game's frame are, and with no game running.
        // `scene`: the level that takes the menu's place, as SceneManager.LoadScene names one. `done`: who awaits it.
        static void Ask(int kind, string member, string text, uint number, string scene,
            global::System.Action<bool, DisconnectReason, string, string> done)
        {
            if (global::System.Threading.Thread.CurrentThread.ManagedThreadId != mainThread)
            {
                throw new global::System.InvalidOperationException(
                    $"{member} must be called on Unity's main thread, like from Update or a button's handler.");
            }
            var asked = new PurrRunner.Asked { kind = (PurrRequest)kind, member = member, text = text, number = number };
            if (!string.IsNullOrEmpty(scene))
            {
                asked.scene = PurrRunner.ScenePath(scene);
                if (asked.scene == null)
                {
                    throw new global::System.ArgumentException(
                        $"{member}: no scene of the build is named \"{scene}\". Add it to File > Build Profiles > Scene List.", nameof(scene));
                }
            }
            if (done != null) asked.done = (ok, reason, message, room) => done(ok, (DisconnectReason)reason, message, room);
            var runner = PurrRunner.current;
            // In a menu before the first level: with the match that level brings
            if (runner == null && (kind == (int)PurrRequest.Start || kind == (int)PurrRequest.Open || kind == (int)PurrRequest.Join
                || (kind == (int)PurrRequest.Connect && done != null)))
            {
                PurrRunner.AskEarly(asked);
                return;
            }
            if (runner == null && kind == (int)PurrRequest.Leave && PurrRunner.ForgetEarly()) return;
            var connectWaiting = runner != null && runner.waiting && kind == (int)PurrRequest.Connect;
            if (runner == null || (!runner.running && !connectWaiting))
            {
                throw new global::System.InvalidOperationException(
                    $"{member} needs a running game, but " +
                    (runner == null
                        ? "there is no enabled PurrRunner yet. Add one to the scene, or call this from Start or later."
                        : runner.waiting
                            ? "the PurrRunner is still waiting for its network. Only Session.Connect works before that."
                            : "the PurrRunner's game didn't start. See the errors above in the Console."));
            }
            // A player is named by the id PurrNet has for it (PlainCSharp.Number), and the session by its place in
            // the match
            if (kind == (int)PurrRequest.Kick || kind == (int)PurrRequest.Ban || kind == (int)PurrRequest.Unban)
            {
                var place = runner.PlaceOf(new PlayerID(number, false));
                if (place == 0)
                {
                    throw new global::System.ArgumentException(
                        $"{member}: player {number} isn't in the match this machine runs. Pass a PlayerID from the match, like a simulated PlayerID field.", "player");
                }
                asked.number = place;
            }
            runner.Ask(asked);
        }

        static void Submit(string command, Entity? entity, object[] values)
        {
            var runner = PurrRunner.current;
            if (runner == null || !runner.running)
            {
                global::UnityEngine.Debug.LogWarning($"Purr: `{command}` was called with no match running, so it wasn't sent.");
                return;
            }
            // Called on an entity that's none (`view.AsEntity().Toss()` where the view shows none, or shows one of this
            // machine's local entities, which no command goes to): refused rather than sent to the match with no entity.
            // PurrCommands.Toss(...) with no entity is the match's.
            if (entity.HasValue && entity.Value == default)
            {
                if (PurrRunner.FirstRefusal(typeof(Entity), "no entity " + command))
                {
                    global::UnityEngine.Debug.LogError($"Purr: `{command}` was called on a GameObject with no match entity, so it wasn't sent. Call it on a match entity, or call it from PurrCommands with no entity for the whole match.");
                }
                return;
            }
            var target = entity.HasValue ? new PurrEntityId { birth = entity.Value.birth, lineage = entity.Value.lineage } : default;
            runner.SendCommand(command, target, values);
        }

        // The entity a PurrEntity's GameObject shows this frame, as game C# has it (`player.AsEntity().Grow(4)`): none
        // where it shows none, or a local entity, which is no Entity (AsLocalEntity), and which a command refuses
        public static Entity AsEntity(this PurrEntity view)
        {
            return view != null && view.showing && !view.local ? new Entity(view.entity.birth, view.entity.lineage) : default;
        }

        public static Entity AsEntity(this PurrEntityId id) => new Entity(id.birth, id.lineage);

        // ...and the local entity it shows, by its local world's handle: none where it shows a match entity or none
        public static LocalEntity AsLocalEntity(this PurrEntity view)
        {
            return view != null && view.showing && view.local ? new LocalEntity(view.entity.birth, view.entity.lineage) : default;
        }

        public static LocalEntity AsLocalEntity(this PurrLocalEntityId id) => new LocalEntity(id.birth, id.lineage);

        // The GameObject a local entity shows through this frame (a view rule's, or a local scene's): what a LocalEntity
        // field of a data struct holds (`runner.GameObjectOf(runner.Get<Lights>().last)`). Null for none, or one nothing
        // shows.
        public static global::UnityEngine.GameObject GameObjectOf(this PurrRunner runner, LocalEntity entity)
        {
            return runner != null ? runner.GameObjectOf(new PurrLocalEntityId { birth = entity.birth, lineage = entity.lineage }) : null;
        }
    }
}
