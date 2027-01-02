// [Worker] calls share one codec and task path. Each task stays with the queue that took it,
// including when a match begins while an independent call is in flight.
using System;
using System.Collections.Generic;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        static int unityThread;
        static Host independent;

        static void CheckThread()
        {
            if (global::System.Threading.Thread.CurrentThread.ManagedThreadId != unityThread)
                throw new InvalidOperationException("Start [Worker] calls on Unity's main thread.");
        }

        static IdentityHost Independent()
        {
            CheckThread();
#if UNITY_EDITOR
            if (independent != null && independent.Generation != PurrNative.Build)
            {
                independent.Retire();
                independent = null;
            }
#endif
            if (independent == null)
            {
                independent = new Host { Own = new PurrWorkQueue() };
#if UNITY_EDITOR
                independent.Generation = PurrNative.Build;
#endif
            }
            return independent;
        }

        static void StopWorkers()
        {
            independent?.Close();
            independent = null;
        }

#if UNITY_EDITOR
        [global::UnityEditor.InitializeOnLoadMethod]
#endif

        [global::UnityEngine.RuntimeInitializeOnLoadMethod(global::UnityEngine.RuntimeInitializeLoadType.SubsystemRegistration)]
        static void HookWorkers()
        {
            unityThread = global::System.Threading.Thread.CurrentThread.ManagedThreadId;
            IdentityWeave.WorkerHost = Independent;
#if UNITY_EDITOR
            global::UnityEditor.AssemblyReloadEvents.beforeAssemblyReload -= StopWorkers;
            global::UnityEditor.AssemblyReloadEvents.beforeAssemblyReload += StopWorkers;
#endif
            global::UnityEngine.Application.quitting -= StopWorkers;
            global::UnityEngine.Application.quitting += StopWorkers;
            PurrRunner.WorkDone = runner =>
            {
                if (host.Runner == runner) host.Worked();
            };
        }

        sealed partial class Host
        {
            internal PurrWorkQueue Own;
            PurrWorkQueue Queue => Own ?? Runner?.WorkQueue;
            bool posted, retired, pumping;

            internal void Retire()
            {
                retired = true;
                if (!posted) Close();
            }

            internal void Close()
            {
#if UNITY_EDITOR
                global::UnityEditor.EditorApplication.update -= Pump;
#endif
                WorkStopped();
                Own?.Dispose();
                Own = null;
            }

            void Schedule()
            {
                if (Own == null || posted || working.Count == 0) return;
                posted = true;
#if UNITY_EDITOR
                global::UnityEditor.EditorApplication.update += Pump;
#else
                global::System.Threading.SynchronizationContext.Current.Post(_ => Pump(), null);
#endif
            }

            void Pump()
            {
#if UNITY_EDITOR
                global::UnityEditor.EditorApplication.update -= Pump;
#endif
                posted = false;
                if (Own == null) return;
                pumping = true;
                try
                {
                    Own.Pump();
                    Worked();
                }
                finally
                {
                    pumping = false;
                }
                Schedule();
                if (retired && !posted) Close();
            }

            // What is kept of a [Worker] for the running game (IdentityWorker.Kept): its place among the game's
            // workers, where each of its parameters goes among its inputs, and where its result is read. What writes
            // and reads each is made the first time a value of its type is given or awaited.
            sealed class Worker
            {
                internal int Index;
                internal int Size;                  // Its inputs' bytes: 0 for one that takes nothing
                internal PurrSchemaField[] Inputs;  // Each parameter's field, in the method's order
                internal object[] Writes;           // PurrCodec<P> of each
                internal int ResultType;
                internal PurrSchemaField Result;
                internal object Reads;              // PurrCodec<T> of its result
                internal bool Refused;              // A value of the call begun couldn't be given
            }

            // A call that waits for its result
            abstract class Waiting
            {
                internal Worker Of;
                internal string Method, Name; // The method's, and its worker's in the game
                internal int ResultType, Generation; // Its result's type, as the game of that generation numbers it
                internal abstract TaskState State { get; }
                internal abstract bool Read(PurrPacket packet, byte* value, uint stride, PurrRunner runner);
            }

            sealed class Waiting<T> : Waiting
            {
                internal TaskState<T> Task;
                internal override TaskState State => Task;

                internal override bool Read(PurrPacket packet, byte* value, uint stride, PurrRunner runner)
                {
                    var codec = (PurrCodec<T>)Of.Reads;
                    if (value == null || Of.Result.offset + (uint)codec.Size > stride) return false;
                    var around = PurrAround.Open();
                    try { Task.value = codec.Read(value + Of.Result.offset, packet, runner, default); }
                    finally { around?.Close(); }
                    return true;
                }
            }

            readonly Dictionary<ulong, Waiting> working = new Dictionary<ulong, Waiting>();
            PurrLocalWriter workWriter;
            byte* workInto;

            // The game's worker of a [Worker] method, by the name its code has there: null, said once, where the game
            // hasn't it or takes other parameters (it was built from other code)
            Worker Found(IdentityWorker worker, PurrSchema schema)
            {
                var index = -1;
                for (var i = 0; i < schema.workers.Length && index < 0; i++)
                {
                    if (schema.workers[i].name == worker.Name) index = i;
                }
                if (index < 0)
                {
                    PurrLayout.Say($"Purr: the compiled game has no worker for {worker.Method}. Build the game again.");
                    return null;
                }
                var inputs = schema.Type(schema.workers[index].inputs);
                var result = schema.Type(schema.workers[index].result);
                var kept = new Worker
                {
                    Index = index, Size = inputs != null ? (int)inputs.size : 0, Inputs = new PurrSchemaField[worker.Inputs.Length],
                    Writes = new object[worker.Inputs.Length], ResultType = schema.workers[index].result, Result = result?.Field("value"),
                };
                var same = kept.Result != null && (inputs != null ? inputs.fields.Length : 0) == worker.Inputs.Length;
                for (var i = 0; same && i < worker.Inputs.Length; i++)
                {
                    kept.Inputs[i] = inputs.Field(worker.Inputs[i]);
                    same = kept.Inputs[i] != null;
                }
                if (same) return kept;
                PurrLayout.Say($"Purr: {worker.Method} isn't what the running game's worker takes and returns. Build the game again.");
                return null;
            }

            internal override bool WorkBegin(IdentityWorker worker)
            {
                CheckThread();
                var queue = Queue;
                if (queue?.Schema == null) return false;
                if (worker.Host != this || worker.Generation != Generation)
                {
                    worker.Host = this;
                    worker.Generation = Generation;
                    worker.Kept = Found(worker, queue.Schema);
                }
                if (!(worker.Kept is Worker kept)) return false;
                kept.Refused = false;
                workInto = queue.WorkBegin(kept.Size, out workWriter);
                return true;
            }

            internal override void WorkGive<P>(IdentityWorker worker, int input, P value)
            {
                var kept = (Worker)worker.Kept;
                if (kept.Refused) return;
                var field = kept.Inputs[input];
                if (kept.Writes[input] == null)
                {
                    var made = PurrCodecs.Make(typeof(P), Queue.Schema, field.shape);
                    if (!(made is PurrCodec<P> fits) || fits.Size != field.size || field.offset + field.size > kept.Size)
                    {
                        PurrLayout.Say($"Purr: {worker.Method} takes `{worker.Inputs[input]}`, a {typeof(P).Name} the game's worker can't be given ({field.type} there). " +
                                       "Pass numbers, text, structs, arrays, lists, dictionaries and sets of those, and build the game again.");
                        kept.Refused = true;
                        return;
                    }
                    kept.Writes[input] = made;
                }
                ((PurrCodec<P>)kept.Writes[input]).Write(value, workInto + field.offset, workWriter, -1);
            }

            internal override bool WorkStart<T>(IdentityWorker worker, out PurrTask<T> task)
            {
                task = default;
                var kept = (Worker)worker.Kept;
                var queue = Queue;
                if (kept.Refused || queue == null) return false;
                if (kept.Reads == null)
                {
                    var made = PurrCodecs.Make(typeof(T), queue.Schema, kept.Result.shape);
                    if (!(made is PurrCodec<T> fits) || fits.Size != kept.Result.size)
                    {
                        PurrLayout.Say($"Purr: {worker.Method} returns a {typeof(T).Name} the game's worker can't give back ({kept.Result.type} there). " +
                                       "Return numbers, text, structs, arrays, lists, dictionaries and sets of those, and build the game again.");
                        worker.Kept = null; // Not asked again for this game
                        return false;
                    }
                    kept.Reads = made;
                }
                // An idle independent queue only pumps while work is pending, so reset any stale
                // per-frame transfer count from an earlier frame before starting fresh work.
                if (Own != null && !posted && !pumping && working.Count == 0) Own.Pump();
                var work = queue.WorkStart(kept.Index, worker.Priority, kept.Size > 0);
                if (work == 0) return false;
                var state = new TaskState<T> { work = work, host = this };
                working[work] = new Waiting<T>
                {
                    Of = kept, Method = worker.Method, Name = worker.Name, ResultType = kept.ResultType, Generation = Generation, Task = state,
                };
                task = new PurrTask<T>(state);
                Schedule();
                return true;
            }

            internal override void WorkPriority(ulong work, WorkerPriority priority)
            {
                if (working.ContainsKey(work)) Queue?.WorkPriority(work, (int)priority);
            }

            internal override void WorkEnd(ulong work)
            {
                if (working.Remove(work)) Queue?.WorkEnd(work);
            }

            // The work that came back since the last frame: each one's result read, its work ended, and what awaits
            // its task run. One the game refused throws why where it is awaited. A game built again while the work ran
            // has started it again, so its result comes in that game's own numbering of types.
            internal void Worked()
            {
                if (working.Count == 0) return;
                var queue = Queue;
                for (var work = queue.WorkNext(); work != 0; work = queue.WorkNext())
                {
                    if (!working.TryGetValue(work, out var waiting))
                    {
                        queue.WorkEnd(work);
                        continue;
                    }
                    working.Remove(work);
                    if (waiting.Generation != Generation) waiting.ResultType = ResultOf(waiting.Name, queue.Schema);
                    var became = queue.WorkResult(work, waiting.ResultType, out var packet, out var value, out var stride);
                    var read = became == 2 && waiting.Read(packet, value, stride, Runner);
                    var why = read ? null : became == 3 ? queue.Refused()
                        : "the running game's worker returned another type than this code's. Build the game again.";
                    queue.WorkEnd(work);
                    var state = waiting.State;
                    state.work = 0;
                    if (read) state.Finish();
                    else if (became == 2 || became == 3)
                        state.Fail(new InvalidOperationException($"{waiting.Method} has no result: {why}"));
                    else state.Abandon();
                    if (working.Count == 0) return;
                }
            }

            static int ResultOf(string name, PurrSchema schema)
            {
                foreach (var worker in schema.workers)
                {
                    if (worker.name == name) return worker.result;
                }
                return -1;
            }

            // The game ended: nothing it was asked comes back
            internal void WorkStopped()
            {
                if (working.Count == 0) return;
                var left = new List<Waiting>(working.Values);
                working.Clear();
                foreach (var waiting in left)
                {
                    waiting.State.work = 0;
                    waiting.State.Abandon();
                }
            }
        }
    }
}
