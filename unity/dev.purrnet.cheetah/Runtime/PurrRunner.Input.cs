using System;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // The player's input set by a script: the game's own IInput struct, which the engine
    // keeps in the local state and each tick's Sample starts from (purr_embed_local_value by the schema's "input").
    public sealed unsafe partial class PurrRunner
    {
        PurrGivenInput inputGiven; // The last one set, which a game keeps over a new build of it itself
        bool inputWaits;           // For a game that hasn't had it: one that isn't there yet, or was started since

        /// <summary>
        /// Sets this player's input: the struct your simulated code reads as <c>in PlayerInput input</c>. The last
        /// value set is what every tick sends, so set it each frame. A bool that was true in any frame since the last
        /// tick is true in the next one, so a short press is never lost. Set before the game runs, it is kept and used
        /// once the game starts. Returns false, with the reason in the Console, if <typeparamref name="T"/> isn't the
        /// game's <c>IInput</c> struct.
        /// </summary>
        public bool SetInput<T>(T input) where T : struct
        {
            if (!(inputGiven is PurrGivenInput<T> given)) inputGiven = given = new PurrGivenInput<T>();
            given.Value = input;
            inputWaits = embed == IntPtr.Zero || schema == null;
            return inputWaits || given.Give(this);
        }

        // Before a frame of a game that hasn't had it
        void GiveInput()
        {
            inputWaits = false;
            inputGiven.Give(this);
        }

        internal bool GiveInput<T>(in T input) where T : struct
        {
            var type = PurrValue<T>.Index(schema);
            if (type < 0 || type != schema.input)
            {
                if (FirstRefusal(typeof(T), NoInput))
                {
                    var name = typeof(T).Name;
                    var own = schema.Type(schema.input)?.name;
                    Debug.LogError(type < 0
                        ? $"Purr: {name} isn't in the running build, so SetInput<{name}> set nothing. Make it the game's input (`public struct {name} : IInput`) and build the game again."
                        : own != null ? $"Purr: {name} isn't this game's input, so SetInput<{name}> set nothing. The game's IInput struct is {own}: pass that."
                        : $"Purr: {name} isn't an input, so SetInput<{name}> set nothing. Declare it as `public struct {name} : IInput`.", this);
                }
                return false;
            }
            if (!Writable<T>(true)) return false;
            localWriter ??= new PurrLocalWriter(this);
            var laid = schema.types[type];
            var into = localWriter.Begin(null, (int)laid.size, schema, laid);
            PurrValue<T>.Write(input, into, laid.size, localWriter, true);
            var bytes = localWriter.Bytes(out var size);
            if (library.LocalValue(embed, (uint)type, 0, 0, bytes, size) != 0) return true;
            NotTaken(typeof(T), $"the {typeof(T).Name} that SetInput gave", this);
            return false;
        }

        abstract class PurrGivenInput
        {
            internal abstract bool Give(PurrRunner runner);
        }

        sealed class PurrGivenInput<T> : PurrGivenInput where T : struct
        {
            internal T Value;

            internal override bool Give(PurrRunner runner) => runner.GiveInput(Value);
        }
    }
}
