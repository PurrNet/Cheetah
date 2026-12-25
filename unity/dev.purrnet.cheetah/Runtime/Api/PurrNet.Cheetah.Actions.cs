// The Input System's actions in simulated code: `jump.WasPressedThisFrame()` in a
// [Simulate] method is a field of the player's input, which Unity works out on the player's machine, with that
// machine's bindings, interactions and processors. The package's generator writes, for each assembly whose simulated
// code reads actions, where each one is found (a field of the class, InputSystem.actions, a manager of the game's) and
// a sampler, hooked up as the game loads. An action is watched after every update of the Input System's, so a tap
// between two frames, or in FixedUpdate's updates, isn't missed; the sampler writes a frame's into the game's local
// singleton `UnityActions`, whose [Gather] fields keep it until a tick's sample takes it.
//
// Public for the generated code alone: a game calls none of it.
#if PURR_INPUT_ACTIONS

using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Reflection;
using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.InputSystem.Controls;
using UnityEngine.InputSystem.LowLevel;

namespace PurrNet.Cheetah
{
    /// <summary>What an action's value is read as. For generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public enum ActionValue { None, Float, Int, Vector2, Vector3 }

    /// <summary>Samples Input System actions for simulated code. Called by generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public static class ActionSampling
    {
        static readonly List<ActionSource> sources = new List<ActionSource>();
        static readonly Action updated = Updated;
        static readonly Action quit = Quit;
        static bool hooked;
        internal static int sampled = -10; // The last frame a runner sampled in: nothing is watched for no game
        internal static bool missed; // What an action is looked for in was there: this player's object, or the asset

        /// <summary>Registers an assembly's sampler and the actions it reads.</summary>
        public static void Add(string singleton, int numbers, ScreenSampling.Sampler sample, params ActionSource[] read)
        {
            foreach (var source in read)
            {
                source.StartOver();
                if (!sources.Contains(source)) sources.Add(source);
            }
            ScreenSampling.Add(singleton, numbers, sample);
            sampled = -10;
            if (hooked) return;
            hooked = true;
            InputSystem.onAfterUpdate += updated;
            Application.quitting += quit;
        }

        /// <summary>
        /// The object of a simulated class whose fields hold this player's actions: one this player owns, or any if
        /// they own none.
        /// </summary>
        public static T Mine<T>(ref T kept) where T : SimulatedIdentity
        {
            if (kept == null || !kept.isOwner) kept = IdentityHost.Current?.Mine(typeof(T)) as T;
            missed |= kept != null && kept.isOwner;
            return kept;
        }

        // An update of the editor's own windows, or the one before rendering, is no update the game reads
        static void Updated()
        {
            if (unchecked(Time.frameCount - sampled) > 2) return;
            var update = InputState.currentUpdateType;
            if ((update & (InputUpdateType.Dynamic | InputUpdateType.Fixed | InputUpdateType.Manual)) == 0) return;
            for (var i = 0; i < sources.Count; i++) sources[i].Updated();
        }

        // Play stopped: the project's actions outlive it in the editor, so what was hooked to them is taken off
        static void Quit()
        {
            InputSystem.onAfterUpdate -= updated;
            Application.quitting -= quit;
            hooked = false;
            for (var i = 0; i < sources.Count; i++) sources[i].StartOver();
        }
    }

    /// <summary>One action that simulated code reads, watched on this player's machine. For generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public sealed class ActionSource
    {
        readonly Func<InputAction> find;
        readonly string said;       // As the game's code names it
        readonly ActionValue value;
        readonly bool enable;       // Set in the Inspector, in a game that enables no action itself: enabled as it is found
        readonly Action<InputAction.CallbackContext> onStarted, onPerformed, onCanceled;

        InputAction action;
        int wait, tries;            // Looks to skip, where none was found
        bool warned;

        // Since the last frame a runner sampled in
        bool pressed, newly, going, started, performed, canceled, completed;
        Vector3 moved;              // The sum of what a mouse's delta or a scroll said, one an update
        Vector3 told, toldMoved;    // The value the last `performed` had, and the sum of those of a delta
        Vector3 telling;
        bool tells;
        bool had;                   // It performed, and wasn't canceled since
        bool shown, before;         // The last frame sampled said it was pressed; and the one before this one
        int taken = -1;             // The frame it was sampled in, -1 for not yet

        /// <summary>An action, found again each frame by <paramref name="find"/>, as games change maps and assets.</summary>
        public ActionSource(string said, ActionValue value, bool enable, Func<InputAction> find)
        {
            this.said = said;
            this.value = value;
            this.enable = enable;
            this.find = find;
            onStarted = _ => { After(); started = going = true; Press(); };
            onPerformed = _ =>
            {
                After();
                performed = going = had = true;
                Press();
                if (value == ActionValue.None) return;
                var now = Read();
                if (IsMovement()) (telling, tells) = (now, true); // A later one of the same update has the update's whole movement
                else told = now;
            };
            onCanceled = _ => { After(); canceled = true; completed |= had; had = false; };
        }

        internal void StartOver()
        {
            Take(null);
            wait = tries = 0;
            warned = had = tells = shown = false;
            told = default;
            Clear();
        }

        void Clear()
        {
            pressed = newly = going = started = performed = canceled = completed = false;
            before = shown;
            moved = toldMoved = default;
            taken = -1;
        }

        // What happens once a frame was sampled is the next one's: the first to say so, a callback in the update or the
        // update's end, starts it over
        void After()
        {
            if (taken >= 0) Clear();
        }

        // Pressed and let go in one update: its callbacks see it held
        void Press() => pressed |= action != null && action.IsPressed();

        void Take(InputAction now)
        {
            if (action != null)
            {
                action.started -= onStarted;
                action.performed -= onPerformed;
                action.canceled -= onCanceled;
                // One that was held and is no longer the one read is let go, as disabling it does
                if (action.inProgress) canceled = true;
                completed |= action.inProgress && had;
                had = false;
            }
            action = now;
            if (now == null) return;
            if (enable && !now.enabled) now.Enable();
            now.started += onStarted;
            now.performed += onPerformed;
            now.canceled += onCanceled;
        }

        void Look()
        {
            if (action == null && wait > 0)
            {
                wait--;
                return;
            }
            InputAction now = null;
            ActionSampling.missed = false;
            try
            {
                now = find();
                // Where it should be, and it isn't: a name no action has, or a field nothing set
                if (now == null && ActionSampling.missed && tries >= 12 && !warned)
                {
                    warned = true;
                    Debug.LogWarning($"Purr: `{said}` is null, so simulated code sees it as not pressed. Check the action's name, and that it is set in the Inspector or in Awake.");
                }
            }
            catch (Exception e)
            {
                // What holds it may not be there yet, as a manager in its first frames
                if (tries >= 12 && !warned)
                {
                    warned = true;
                    Debug.LogWarning($"Purr: `{said}` can't be read, so simulated code sees it as not pressed. {e.GetType().Name}: {e.Message}");
                }
            }
            if (now == null)
            {
                if (tries < 60) tries++;
                wait = tries;
            }
            else tries = 0;
            if (!ReferenceEquals(now, action)) Take(now);
        }

        internal void Updated()
        {
            After();
            Look();
            if (action == null) return;
            newly |= action.WasPressedThisFrame();
            pressed |= newly || action.IsPressed();
            going |= action.inProgress;
            if (value == ActionValue.None) return;
            if (IsMovement()) moved += Read();
            if (!tells) return;
            toldMoved += telling;
            tells = false;
        }

        // Whether what drives it is a mouse's movement or a scroll: what it moved in an update, 0 with none
        bool IsMovement()
        {
            var control = action.activeControl;
            return control is DeltaControl || control != null && control.parent is DeltaControl;
        }

        Vector3 Read()
        {
            try
            {
                switch (value)
                {
                    case ActionValue.Float: return new Vector3(action.ReadValue<float>(), 0f, 0f);
                    case ActionValue.Int: return new Vector3(action.ReadValue<int>(), 0f, 0f);
                    case ActionValue.Vector2: return action.ReadValue<Vector2>();
                    case ActionValue.Vector3: return action.ReadValue<Vector3>();
                }
            }
            catch (InvalidOperationException e)
            {
                if (!warned) Debug.LogError($"Purr: `{said}.ReadValue<{(value == ActionValue.Float ? "float" : value == ActionValue.Int ? "int" : value.ToString())}>()` doesn't match the action's control type, so simulated code reads zero. {e.Message}");
                warned = true;
            }
            return default;
        }

        // ---- A frame's, for the sampler ----

        /// <summary>Starts a frame's reads. Two runners of one frame read the same.</summary>
        public void Begin()
        {
            var frame = Time.frameCount;
            ActionSampling.sampled = frame;
            if (taken >= 0 && taken != frame) Clear();
            if (taken < 0 && action == null) Look();
            taken = frame;
            shown = pressed || action != null && action.IsPressed();
        }

        /// <summary>
        /// Whether it is pressed now, or was since the last frame: 1, or 2 where the last frame said so of another press,
        /// which ended since.
        /// </summary>
        public float Pressed => !shown ? 0f : newly && before ? 2f : 1f;
        /// <summary>Whether it is in progress now, or was since the last frame.</summary>
        public float InProgress => going || action != null && action.inProgress ? 1f : 0f;
        /// <summary>Whether it is in progress now.</summary>
        public float Active => action != null && action.inProgress ? 1f : 0f;
        /// <summary>Whether it started since the last frame.</summary>
        public float Started => started ? 1f : 0f;
        /// <summary>Whether it performed since the last frame.</summary>
        public float Performed => performed ? 1f : 0f;
        /// <summary>Whether it was canceled since the last frame.</summary>
        public float Canceled => canceled ? 1f : 0f;
        /// <summary>Whether it completed since the last frame.</summary>
        public float Completed => completed ? 1f : 0f;
        /// <summary>Its value now, or zero while a mouse's movement or a scroll drives it.</summary>
        public Vector3 Value => action == null || IsMovement() ? default : Read();
        /// <summary>The movement since the last frame, if a mouse's movement or a scroll drives it.</summary>
        public Vector3 Moved => moved;
        /// <summary>The value it last performed with.</summary>
        public Vector3 Told => told;
        /// <summary>The movement it performed with since the last frame.</summary>
        public Vector3 ToldMoved => toldMoved;
    }

    /// <summary>A non-public member that holds an action. For generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public sealed class ActionMember<TOwner, TValue>
    {
        readonly FieldInfo held;
        readonly Func<TOwner, TValue> read;
        readonly Func<TValue> readStatic;

        public ActionMember(string name)
        {
            const BindingFlags all = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Static | BindingFlags.Instance | BindingFlags.DeclaredOnly;
            held = typeof(TOwner).GetField(name, all);
            var getter = held != null ? null : typeof(TOwner).GetProperty(name, all)?.GetGetMethod(true);
            if (getter == null)
            {
                if (held == null) Debug.LogError($"`{typeof(TOwner).Name}.{name}` isn't in this build, so the input it names isn't read. Mark it [UnityEngine.Scripting.Preserve], or lower Managed Stripping Level in the Player settings.");
                return;
            }
            if (getter.IsStatic) readStatic = (Func<TValue>)Delegate.CreateDelegate(typeof(Func<TValue>), getter);
            else read = (Func<TOwner, TValue>)Delegate.CreateDelegate(typeof(Func<TOwner, TValue>), getter);
        }

        public TValue Of(TOwner on) => held != null ? (TValue)held.GetValue(on) : read != null ? read(on) : default;
        public TValue Static => held != null ? (TValue)held.GetValue(null) : readStatic != null ? readStatic() : default;
    }

    /// <summary>An action or a map looked up by name, kept until what it is looked up in changes. For generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public sealed class ActionLookup<TIn, TFound> where TIn : class where TFound : class
    {
        readonly Func<TIn, TFound> look;
        TIn last;
        TFound found;

        public ActionLookup(Func<TIn, TFound> look) => this.look = look;

        public TFound In(TIn from)
        {
            if (found != null && ReferenceEquals(from, last)) return found;
            last = from;
            found = look(from);
            ActionSampling.missed |= found == null;
            return found;
        }
    }

    /// <summary>
    /// What the lowering reads a callback's action by (<c>jump.performed += OnJump</c> in simulated code). Called by
    /// no game.
    /// </summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public static class ActionCallbacks
    {
        public static bool Started(InputAction action) => false;
        public static bool Performed(InputAction action) => false;
        public static bool Canceled(InputAction action) => false;
        public static bool Active(InputAction action) => false;
        public static T Value<T>(InputAction action) where T : struct => default;
    }
}
#endif
