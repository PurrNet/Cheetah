using System;
using System.Collections.Generic;
using System.Linq;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // The player's input set by a script: the game's own IInput structs, each set on its own, which the engine
    // keeps in the local state and each tick's Sample starts from (purr_embed_local_value by the schema's "inputs").
    public sealed unsafe partial class PurrRunner
    {
        readonly List<PurrGivenInput> inputsGiven = new(); // The last of each type set, which a game keeps over a new build of it itself
        bool inputWaits; // For a game that hasn't had them: one that isn't there yet, or was started since

        /// <summary>
        /// Sets this player's input: the struct your simulated code reads as <c>in PlayerInput input</c>. The last
        /// value set is what every tick sends, so set it each frame. A bool that was true in any frame since the last
        /// tick is true in the next one, so a short press is never lost. An <c>[Accumulate]</c> field is added to what was
        /// set of it since the last tick, so give it this frame's alone. Set before the game runs, the input is kept and
        /// used once the game starts, with nothing in its <c>[Accumulate]</c> fields. A game with several <c>IInput</c>
        /// structs sets each on its own, and the others stay as they are. Returns false, with the reason in the Console,
        /// if <typeparamref name="T"/> isn't an <c>IInput</c> struct of the game's.
        /// </summary>
        public bool SetInput<T>(T input) where T : struct
        {
            PurrGivenInput<T> given = null;
            for (var i = 0; i < inputsGiven.Count && given == null; i++) given = inputsGiven[i] as PurrGivenInput<T>;
            if (given == null) inputsGiven.Add(given = new PurrGivenInput<T>());
            given.Value = input;
            if (embed == IntPtr.Zero || schema == null) return inputWaits = true;
            return inputWaits ? GiveInputs(given) : given.Give(this, false);
        }

        // All of them, to a game that hasn't had them, before a frame of it. Whether it took `asked`, which was set just now:
        // what moved before is in none of this game's ticks
        bool GiveInputs(PurrGivenInput asked)
        {
            inputWaits = false;
            var took = false;
            for (var i = inputsGiven.Count - 1; i >= 0; i--) // From the last, as one that is no input goes
            {
                var given = inputsGiven[i];
                took |= given.Give(this, given != asked) && given == asked;
            }
            return took;
        }

        internal bool GiveInput<T>(in T input, bool waited) where T : struct
        {
            var type = PurrValue<T>.Index(schema);
            if (type < 0 || Array.IndexOf(schema.inputs, type) < 0)
            {
                inputsGiven.RemoveAll(given => given is PurrGivenInput<T>); // Or the next game would refuse it again
                if (FirstRefusal(typeof(T), NoInput))
                {
                    var name = typeof(T).Name;
                    // (The one made for what the code reads of the camera and of Input Actions is none of the game's)
                    var own = schema.inputs.Select(one => schema.Type(one)?.name).Where(one => one != null && one != "UnityInput" && !one.StartsWith("purr_")).ToArray();
                    Debug.LogError(type < 0
                        ? $"Purr: {name} isn't in the running build, so SetInput<{name}> set nothing. Make it the game's input (`public struct {name} : IInput`) and build the game again."
                        : own.Length > 1 ? $"Purr: {name} isn't an input of this game's, so SetInput<{name}> set nothing. The game's IInput structs are {string.Join(", ", own)}: pass one of those."
                        : own.Length == 1 ? $"Purr: {name} isn't this game's input, so SetInput<{name}> set nothing. The game's IInput struct is {own[0]}: pass that."
                        : $"Purr: {name} isn't an input, so SetInput<{name}> set nothing. Declare it as `public struct {name} : IInput`.", this);
                }
                return false;
            }
            if (!Writable<T>(true)) return false;
            localWriter ??= new PurrLocalWriter(this);
            var laid = schema.types[type];
            var into = localWriter.Begin(null, (int)laid.size, schema, laid);
            PurrValue<T>.Write(input, into, laid.size, localWriter, true);
            if (waited)
                foreach (var field in laid.fields)
                    if (field.accumulate) UnsafeUtility.MemClear(into + field.offset, field.size);
            var bytes = localWriter.Bytes(out var size);
            if (library.LocalValue(embed, (uint)type, 0, 0, bytes, size) != 0) return true;
            NotTaken(typeof(T), $"the {typeof(T).Name} that SetInput gave", this);
            return false;
        }

        abstract class PurrGivenInput
        {
            internal abstract bool Give(PurrRunner runner, bool waited);
        }

        sealed class PurrGivenInput<T> : PurrGivenInput where T : struct
        {
            internal T Value;

            internal override bool Give(PurrRunner runner, bool waited) => runner.GiveInput(Value, waited);
        }
    }
}
