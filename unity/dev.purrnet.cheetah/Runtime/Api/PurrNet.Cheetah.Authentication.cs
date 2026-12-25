// Who may join a match, found out by the game's own code. The same file in Unity's package and Godot's addon
// (compiler/csharp/Authenticator/test.mjs holds them to be one), and what the program beside a dedicated server runs.
using System;
using System.Collections;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace PurrNet.Cheetah
{
    /// <summary>The result of checking a joining player: <see cref="Accept"/> or <see cref="Deny"/>.</summary>
    public readonly struct AuthenticationResult
    {
        /// <summary>True if the player can join.</summary>
        public readonly bool accepted;
        /// <summary>The player's account, if they can join.</summary>
        public readonly string account;
        /// <summary>What the player is told, if they can't join.</summary>
        public readonly string message;

        AuthenticationResult(bool accepted, string account, string message)
        {
            this.accepted = accepted;
            this.account = account;
            this.message = message;
        }

        /// <summary>
        /// Lets the player in. <paramref name="account"/> must be unique to the player and never change, like a Steam
        /// ID. A player who joins again with the same account gets their place back while the slot is still theirs.
        /// </summary>
        public static AuthenticationResult Accept(string account)
        {
            if (string.IsNullOrEmpty(account))
                throw new ArgumentException("AuthenticationResult.Accept needs the player's account, like a Steam ID. If the check found no one, return AuthenticationResult.Deny(\"why\").", nameof(account));
            return new AuthenticationResult(true, account, null);
        }

        /// <summary>Refuses the player and shows them <paramref name="message"/>, up to 255 bytes.</summary>
        public static AuthenticationResult Deny(string message)
        {
            return new AuthenticationResult(false, null, message);
        }
    }

    /// <summary>Checks who can join. Derive from <see cref="MatchAuthenticator{T}"/>.</summary>
#if UNITY_5_3_OR_NEWER
    [UnityEngine.Scripting.RequireDerived]
#endif
    public abstract class MatchAuthenticator
    {
        private protected MatchAuthenticator()
        {
        }

        /// <summary>Called by the package on the joining machine. Returns the bytes to send to the host.</summary>
        [EditorBrowsable(EditorBrowsableState.Never)]
        public abstract Task<byte[]> Prove();

        /// <summary>Called by the package on the host, with the bytes a joining machine sent.</summary>
        [EditorBrowsable(EditorBrowsableState.Never)]
        public abstract Task<AuthenticationResult> Check(byte[] proof);
    }

    /// <summary>
    /// Checks who can join a match, like with a Steam ticket, a login token or a password. Set it once with
    /// <c>[assembly: Settings(authenticator = typeof(SteamAuth))]</c>. On each join, <see cref="GetClientPayload"/>
    /// runs on the joining machine, then <see cref="ValidateClientPayload"/> on the host. The player is in the match
    /// only once it accepts. With a dedicated server, the check runs in its own program without the engine.
    /// </summary>
    /// <typeparam name="T">
    /// What the joining machine sends, up to 4,096 bytes. Use text, bytes, a number, or a class or struct with public
    /// fields of those, enums, arrays, <c>List</c>s or other such types.
    /// </typeparam>
    public abstract class MatchAuthenticator<T> : MatchAuthenticator
    {
        /// <summary>
        /// Runs on the joining machine. Returns proof of who the player is. To cancel the join, throw an exception. Its
        /// message is shown to the player.
        /// </summary>
        protected abstract Task<T> GetClientPayload();

        /// <summary>
        /// Runs on the host, for up to 30 seconds. Checks <paramref name="payload"/> and returns who sent it. Don't
        /// trust anything in it until you've checked it.
        /// </summary>
        protected abstract Task<AuthenticationResult> ValidateClientPayload(T payload);

        /// <inheritdoc/>
        [EditorBrowsable(EditorBrowsableState.Never)]
        public sealed override async Task<byte[]> Prove()
        {
            return PayloadBytes.Write(await GetClientPayload(), typeof(T));
        }

        /// <inheritdoc/>
        [EditorBrowsable(EditorBrowsableState.Never)]
        public sealed override async Task<AuthenticationResult> Check(byte[] proof)
        {
            if (!PayloadBytes.Read(proof, typeof(T), out var payload))
                return AuthenticationResult.Deny("The server couldn't read this player's login data.");
            return await ValidateClientPayload((T)payload);
        }
    }

    // A payload as bytes: its public fields by name, so both machines agree whatever order they're declared in
    static class PayloadBytes
    {
        const int Deepest = 16;

        public static byte[] Write(object value, Type type)
        {
            using var stream = new MemoryStream();
            using (var writer = new BinaryWriter(stream, new UTF8Encoding(false)))
                Write(writer, value, type, type.Name, 0);
            return stream.ToArray();
        }

        public static bool Read(byte[] bytes, Type type, out object value)
        {
            value = null;
            try
            {
                using var reader = new BinaryReader(new MemoryStream(bytes ?? Array.Empty<byte>(), false), new UTF8Encoding(false, true));
                value = Read(reader, type, 0);
                return reader.BaseStream.Position == reader.BaseStream.Length;
            }
            catch (Exception e) when (e is IOException || e is ArgumentException || e is FormatException || e is OverflowException)
            {
                return false;
            }
        }

        static Type ItemOf(Type type)
        {
            return type.IsArray && type.GetArrayRank() == 1 ? type.GetElementType()
                : type.IsGenericType && type.GetGenericTypeDefinition() == typeof(List<>) ? type.GetGenericArguments()[0] : null;
        }

        static FieldInfo[] FieldsOf(Type type)
        {
            return type.GetFields(BindingFlags.Public | BindingFlags.Instance).Where(f => !f.IsInitOnly)
                .OrderBy(f => f.Name, StringComparer.Ordinal).ToArray();
        }

        static void Write(BinaryWriter w, object value, Type type, string where, int depth)
        {
            if (depth > Deepest)
                throw new InvalidOperationException($"{where} is nested more than {Deepest} levels deep, so it can't be sent. Send a token instead");
            if (!type.IsValueType)
            {
                w.Write(value != null);
                if (value == null) return;
            }
            if (type.IsEnum)
            {
                w.Write(Convert.GetTypeCode(value) == TypeCode.UInt64 ? unchecked((long)Convert.ToUInt64(value)) : Convert.ToInt64(value));
                return;
            }
            switch (value)
            {
                case bool v: w.Write(v); return;
                case byte v: w.Write(v); return;
                case sbyte v: w.Write(v); return;
                case short v: w.Write(v); return;
                case ushort v: w.Write(v); return;
                case char v: w.Write((ushort)v); return;
                case int v: w.Write(v); return;
                case uint v: w.Write(v); return;
                case long v: w.Write(v); return;
                case ulong v: w.Write(v); return;
                case float v: w.Write(v); return;
                case double v: w.Write(v); return;
                case string v: w.Write(v); return;
                case byte[] v when type == typeof(byte[]): w.Write(v.Length); w.Write(v); return;
            }
            var item = ItemOf(type);
            if (item != null)
            {
                var list = (IList)value;
                w.Write(list.Count);
                foreach (var one in list) Write(w, one, item, where, depth + 1);
                return;
            }
            var fields = type.IsPrimitive || type.IsPointer || type.IsInterface || type.IsAbstract || typeof(Delegate).IsAssignableFrom(type)
                || type.Namespace == "System" || type.Namespace?.StartsWith("System.", StringComparison.Ordinal) == true ? Array.Empty<FieldInfo>() : FieldsOf(type);
            if (fields.Length == 0)
                throw new InvalidOperationException($"{where} is a {type.Name}, which can't be sent. Use text, bytes, numbers, enums, arrays, lists, or a class or struct with those in public fields");
            foreach (var field in fields) Write(w, field.GetValue(value), field.FieldType, where + "." + field.Name, depth + 1);
        }

        // As BinaryReader.ReadString has it, which on Mono makes room for the length it's told before there's any text
        static string ReadText(BinaryReader r)
        {
            var size = 0;
            for (var shift = 0; ; shift += 7)
            {
                var part = r.ReadByte();
                if (shift == 28 && part > 7) throw new FormatException(); // Past what an int holds
                size |= (part & 0x7f) << shift;
                if (part < 0x80) break;
            }
            if (size > r.BaseStream.Length - r.BaseStream.Position) throw new FormatException();
            return new UTF8Encoding(false, true).GetString(r.ReadBytes(size));
        }

        static object Read(BinaryReader r, Type type, int depth)
        {
            if (depth > Deepest) throw new FormatException();
            if (!type.IsValueType && !r.ReadBoolean()) return null;
            if (type.IsEnum) return Enum.ToObject(type, r.ReadInt64());
            if (type == typeof(bool)) return r.ReadBoolean();
            if (type == typeof(byte)) return r.ReadByte();
            if (type == typeof(sbyte)) return r.ReadSByte();
            if (type == typeof(short)) return r.ReadInt16();
            if (type == typeof(ushort)) return r.ReadUInt16();
            if (type == typeof(char)) return (char)r.ReadUInt16();
            if (type == typeof(int)) return r.ReadInt32();
            if (type == typeof(uint)) return r.ReadUInt32();
            if (type == typeof(long)) return r.ReadInt64();
            if (type == typeof(ulong)) return r.ReadUInt64();
            if (type == typeof(float)) return r.ReadSingle();
            if (type == typeof(double)) return r.ReadDouble();
            if (type == typeof(string)) return ReadText(r);
            var left = r.BaseStream.Length - r.BaseStream.Position;
            if (type == typeof(byte[]))
            {
                var size = r.ReadInt32();
                if (size < 0 || size > left) throw new FormatException();
                return r.ReadBytes(size);
            }
            var item = ItemOf(type);
            if (item != null)
            {
                var count = r.ReadInt32();
                if (count < 0 || count > left) throw new FormatException(); // Each takes a byte at least
                var list = type.IsArray ? Array.CreateInstance(item, count) : (IList)Activator.CreateInstance(type);
                for (var i = 0; i < count; i++)
                {
                    var one = Read(r, item, depth + 1);
                    if (type.IsArray) list[i] = one;
                    else list.Add(one);
                }
                return list;
            }
            var fields = FieldsOf(type);
            if (fields.Length == 0) throw new FormatException();
            var value = Activator.CreateInstance(type);
            foreach (var field in fields) field.SetValue(value, Read(r, field.FieldType, depth + 1));
            return value;
        }
    }

    /// <summary>
    /// An authenticator's host half as the program beside a dedicated server: a proof a line on its input, an answer a
    /// line on its output (platform/src/authenticator.h). Every check runs on one thread, as it does in a game.
    /// </summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public static class AuthenticatorProgram
    {
        sealed class OneThread : SynchronizationContext
        {
            public readonly BlockingCollection<(SendOrPostCallback call, object state)> waiting = new BlockingCollection<(SendOrPostCallback, object)>();

            public override void Post(SendOrPostCallback d, object state)
            {
                try
                {
                    waiting.Add((d, state));
                }
                catch (InvalidOperationException)
                {
                    // Over already: nobody waits for this answer
                }
            }

            public override void Send(SendOrPostCallback d, object state) => throw new NotSupportedException();
        }

        /// <summary>Runs until its input ends.</summary>
        public static int Run(MatchAuthenticator authenticator)
        {
            var thread = new OneThread();
            SynchronizationContext.SetSynchronizationContext(thread);
            var input = new StreamReader(Console.OpenStandardInput(), new UTF8Encoding(false));
            var output = new StreamWriter(Console.OpenStandardOutput(), new UTF8Encoding(false)) { AutoFlush = true, NewLine = "\n" };
            Console.SetOut(TextWriter.Synchronized(output)); // A line the check prints doesn't come in the middle of an answer
            var reading = new Thread(() =>
            {
                for (string line; (line = input.ReadLine()) != null;)
                {
                    var parts = line.Split(' ');
                    if (parts.Length == 3 && parts[0] == "check") thread.Post(_ => Answer(authenticator, parts[1], parts[2]), null);
                }
                thread.waiting.CompleteAdding();
            }) { IsBackground = true };
            reading.Start();
            Console.Out.WriteLine("purr-auth ready");
            foreach (var (call, state) in thread.waiting.GetConsumingEnumerable()) call(state);
            return 0;
        }

        static async void Answer(MatchAuthenticator authenticator, string id, string proof)
        {
            AuthenticationResult result;
            try
            {
                result = await authenticator.Check(Convert.FromBase64String(proof));
            }
            catch (Exception e)
            {
                Console.Error.WriteLine($"purr: {authenticator.GetType().Name}.ValidateClientPayload failed, so the player was refused{Why(e)}: {e}");
                Console.Out.WriteLine($"purr-auth fail {id} "); // The server has the words the player is told
                return;
            }
            var text = Convert.ToBase64String(Encoding.UTF8.GetBytes((result.accepted ? result.account : result.message) ?? ""));
            Console.Out.WriteLine($"purr-auth {(result.accepted ? "accept" : "deny")} {id} {text}");
        }

        static string Why(Exception e)
        {
            return e is FileNotFoundException missing && missing.FileName != null && (missing.FileName.StartsWith("UnityEngine", StringComparison.Ordinal) || missing.FileName.StartsWith("GodotSharp", StringComparison.Ordinal))
                ? " (it uses the engine, which a dedicated server doesn't have)" : "";
        }
    }
}
