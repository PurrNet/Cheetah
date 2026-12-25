// The game's C# authenticator, [assembly: Settings(authenticator = typeof(SteamAuth))], as the runner's GDScript asks it
// (runtime/purr_authentication.gd). Compiled into the game's own assembly, as a script of its project, so the runner can
// load it by its path.
#nullable enable
using System;
using System.Collections.Generic;
using System.Reflection;
using System.Threading.Tasks;
using Godot;

namespace PurrNet.Cheetah
{
    public partial class PurrCSharpAuthenticator : RefCounted
    {
        Type? kind;
        MatchAuthenticator? made;
        Task<byte[]>? proving;
        readonly List<(long id, Task<AuthenticationResult> task)> checking = new();

        /// <summary>Whether the game names one.</summary>
        public bool Named()
        {
            foreach (var assembly in AppDomain.CurrentDomain.GetAssemblies())
            {
                if (assembly.IsDynamic || !assembly.IsDefined(typeof(SettingsAttribute), false)) continue;
                foreach (var settings in assembly.GetCustomAttributes<SettingsAttribute>())
                {
                    if (settings.authenticator != null && typeof(MatchAuthenticator).IsAssignableFrom(settings.authenticator)) kind = settings.authenticator;
                }
            }
            return kind != null;
        }

        MatchAuthenticator Made()
        {
            if (made != null) return made;
            try
            {
                if (kind == null) throw new InvalidOperationException("Set the match authenticator before checking players.");
                return made = (MatchAuthenticator)Activator.CreateInstance(kind, true)!;
            }
            catch (TargetInvocationException e)
            {
                throw e.InnerException ?? e;
            }
        }

        /// <summary>This machine joins: its proof is asked for, and comes by <see cref="Proven"/>.</summary>
        public void Prove()
        {
            try
            {
                proving = Made().Prove();
            }
            catch (Exception e)
            {
                proving = Task.FromException<byte[]>(e);
            }
        }

        /// <summary>The proof and "", or nothing and why there is none; empty until either is there.</summary>
        public Godot.Collections.Array Proven()
        {
            var said = new Godot.Collections.Array();
            if (proving == null || !proving.IsCompleted) return said;
            var done = proving;
            proving = null;
            var thrown = Thrown(done);
            if (thrown != null) GD.PushError(thrown.ToString());
            said.Add(thrown == null ? done.Result ?? Array.Empty<byte>() : Array.Empty<byte>());
            said.Add(thrown == null ? "" : string.IsNullOrEmpty(thrown.Message) ? thrown.GetType().Name : thrown.Message);
            return said;
        }

        /// <summary>A proof another machine sent this one, which hosts: what came of it comes by <see cref="Checked"/>.</summary>
        public void Check(long id, byte[] proof)
        {
            Task<AuthenticationResult> task;
            try
            {
                task = Made().Check(proof);
            }
            catch (Exception e)
            {
                task = Task.FromException<AuthenticationResult>(e);
            }
            checking.Add((id, task));
        }

        /// <summary>The checks that ended since: each one's id, its account ("" where it isn't let in) and its message, null for a check that broke.</summary>
        public Godot.Collections.Array Checked()
        {
            var said = new Godot.Collections.Array();
            for (var i = 0; i < checking.Count; i++)
            {
                var (id, task) = checking[i];
                if (!task.IsCompleted) continue;
                checking.RemoveAt(i--);
                var thrown = Thrown(task);
                if (thrown != null) GD.PushError(thrown.ToString());
                var accepted = thrown == null && task.Result.accepted;
                said.Add(new Godot.Collections.Array { id, accepted ? task.Result.account : "", thrown != null ? default(Variant) : accepted ? "" : task.Result.message ?? "" });
            }
            return said;
        }

        static Exception? Thrown(Task done)
        {
            return done.Exception != null ? done.Exception.GetBaseException() : done.IsCanceled ? new OperationCanceledException() : null;
        }
    }
}
