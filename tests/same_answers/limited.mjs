// Runs a program that no one wrote by hand, which may ask for more and more memory or never end: 1 GB a process and
// 20 seconds, two of them at once. One that goes over is stopped with all it started, and what it went over is said.
// What builds it first is no such program (a compiler takes over 1 GB for a game of 300): 4 GB and 5 minutes.
import { spawn } from "node:child_process";

export const MOST_MEMORY = 2 ** 30, MOST_SECONDS = 20;
const AT_ONCE = 2, TO_BUILD = 300, MOST_TO_BUILD = 2 ** 32; // Seconds and bytes, of what comes before the program itself
const windows = process.platform === "win32";

// Windows holds a job to a limit itself: a process that goes over gets no more memory. What Node has no call for is asked
// of one PowerShell: `hold <pid> <bytes>`, `begin <pid> <bytes>` (from here on, for all it has started too), `peak <pid>`
// (the most a process of it had, since it began where it did and 0 where what built it had more, and it's let go) and
// `stop <pid>`
const KEEPER = `Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class Keeper
{
    [StructLayout(LayoutKind.Sequential)] struct Limits
    {
        public long ProcessTime, JobTime; public uint Flags; public UIntPtr Least, Most; public uint Active; public UIntPtr Affinity; public uint Priority, Scheduling;
        public ulong Reads, Writes, Others, Read, Written, Other; public UIntPtr Memory, JobMemory, Peak, JobPeak;
    }
    [DllImport("kernel32")] static extern IntPtr CreateJobObject(IntPtr security, string name);
    [DllImport("kernel32")] static extern bool SetInformationJobObject(IntPtr job, int kind, ref Limits limits, int size);
    [DllImport("kernel32")] static extern bool QueryInformationJobObject(IntPtr job, int kind, ref Limits limits, int size, IntPtr got);
    [DllImport("kernel32", EntryPoint = "QueryInformationJobObject")] static extern bool QueryProcesses(IntPtr job, int kind, IntPtr ids, int size, IntPtr got);
    [DllImport("kernel32")] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32")] static extern bool TerminateJobObject(IntPtr job, uint code);
    [DllImport("kernel32")] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr handle);
    static readonly Dictionary<int, IntPtr> held = new Dictionary<int, IntPtr>(), begun = new Dictionary<int, IntPtr>();
    static readonly Dictionary<int, ulong> built = new Dictionary<int, ulong>();
    static ulong Peak(IntPtr job)
    {
        var limits = new Limits();
        QueryInformationJobObject(job, 9, ref limits, Marshal.SizeOf(typeof(Limits)), IntPtr.Zero);
        return (ulong)limits.Peak;
    }
    static IntPtr Job(uint flags, ulong most)
    {
        var limits = new Limits { Flags = flags | 0x100, Memory = (UIntPtr)most }; // (so many bytes a process)
        IntPtr job = CreateJobObject(IntPtr.Zero, null);
        SetInformationJobObject(job, 9, ref limits, Marshal.SizeOf(typeof(Limits)));
        return job;
    }
    static bool Put(IntPtr job, int pid)
    {
        IntPtr process = OpenProcess(0x101, false, pid);
        bool put = AssignProcessToJobObject(job, process);
        CloseHandle(process);
        return put;
    }
    static ulong Ask(string what, int pid, ulong most)
    {
        IntPtr job, inner;
        if (what == "hold") return Put(held[pid] = Job(0x2000, most), pid) ? 1u : 0u; // (all of it ends with the job)
        if (!held.TryGetValue(pid, out job)) return 0;
        if (what == "stop") return TerminateJobObject(job, 1) ? 1u : 0u;
        if (what == "begin")
        {
            built[pid] = Peak(job); // (a process takes the most it ever had into the next job)
            // A job within the job. What it starts from here on is in it too, and what it had started is put there
            Put(begun[pid] = Job(0, most), pid);
            IntPtr ids = Marshal.AllocHGlobal(8 + 8 * 256);
            if (QueryProcesses(job, 3, ids, 8 + 8 * 256, IntPtr.Zero))
                for (int i = 0; i < Marshal.ReadInt32(ids, 4); i++) Put(begun[pid], (int)Marshal.ReadInt64(ids, 8 + 8 * i));
            Marshal.FreeHGlobal(ids);
            return 1;
        }
        ulong peak = Peak(begun.TryGetValue(pid, out inner) ? inner : job), before;
        if (built.TryGetValue(pid, out before) && peak <= before) peak = 0;
        built.Remove(pid);
        if (begun.Remove(pid)) CloseHandle(inner);
        CloseHandle(job);
        held.Remove(pid);
        return peak;
    }
    public static void Run()
    {
        Console.WriteLine("ready");
        for (string line; (line = Console.ReadLine()) != null;)
        {
            string[] parts = line.Split(' ');
            Console.WriteLine(Ask(parts[0], int.Parse(parts[1]), ulong.Parse(parts[2])));
        }
    }
}
'@
[Keeper]::Run()`;

let keeper = null;
function kept() {
    if (keeper) return keeper;
    const child = spawn("powershell.exe", ["-NoProfile", "-NonInteractive", "-EncodedCommand", Buffer.from(KEEPER, "utf16le").toString("base64")], { windowsHide: true });
    const waiting = [];
    let said = "", wrong = "";
    const answered = () => waiting.shift();
    child.stdout.setEncoding("utf8").on("data", text => {
        const lines = (said += text).split(/\r?\n/);
        said = lines.pop();
        for (const line of lines) answered()?.done(line);
        if (!waiting.length) for (const one of [child, child.stdout]) one.unref();
    });
    child.stderr.setEncoding("utf8").on("data", text => { wrong += text; }).unref();
    const gone = why => { while (waiting.length) answered().fail(Error(`PowerShell, which holds generated programs to ${gigabytes(MOST_MEMORY)}, ${why}\n${wrong}`)); };
    child.on("error", e => gone(`doesn't start: ${e.message}`));
    child.on("close", code => gone(`ended with ${code}`));
    child.stdin.on("error", () => {}).unref();
    const answer = () => new Promise((done, fail) => {
        for (const one of [child, child.stdout]) one.ref();
        waiting.push({ done, fail });
    });
    const ready = answer();
    return keeper = async (what, pid, most = 0) => {
        await ready;
        child.stdin.write(`${what} ${pid} ${most}\n`);
        return Number(await answer());
    };
}

// Elsewhere: the memory of each process of its group by its id, asked a few times a second
const memories = group => new Promise(done => {
    const ps = spawn("ps", ["-A", "-o", "pgid=,pid=,rss="]);
    let said = "";
    ps.stdout.setEncoding("utf8").on("data", text => { said += text; });
    ps.on("error", () => done(new Map()));
    ps.on("close", () => done(new Map(said.split("\n").map(line => line.trim().split(/\s+/).map(Number)).filter(([its]) => its === group).map(([, pid, kb]) => [pid, kb * 1024]))));
});

let running = 0;
const queue = [];

// { status, said, over }: `over` is what it went over, where it did. `begins` is what it says as the program itself starts,
// for one that builds it first
export async function limited(program, args, { env = process.env, begins, seconds = MOST_SECONDS } = {}) {
    if (windows) await kept()("peak", 0); // It's there before the program is
    while (running >= AT_ONCE) await new Promise(next => queue.push(next));
    running++;
    try {
        return await run(program, args, env, begins, seconds);
    } finally {
        running--;
        queue.shift()?.();
    }
}

async function run(program, args, env, begins, seconds) {
    const child = spawn(program, args, { env, windowsHide: true, detached: !windows, stdio: ["ignore", "pipe", "pipe"] });
    let said = "", over = null, late, watch, built = new Map(), begun = !begins, most = begins ? MOST_TO_BUILD : MOST_MEMORY;
    const ended = new Promise((done, fail) => {
        child.on("error", e => fail(Error(`${program} doesn't run (${e.message})`)));
        child.on("close", (code, signal) => done(code ?? signal));
    });
    ended.catch(() => {});
    const stop = async why => {
        over ??= why;
        if (windows) await kept()("stop", child.pid);
        else try { process.kill(-child.pid, "SIGKILL"); } catch { /* It has just ended */ }
    };
    const within = longest => {
        clearTimeout(late);
        late = setTimeout(stop, longest * 1000, `${longest} seconds`);
    };
    within(begins ? TO_BUILD : seconds);
    for (const stream of [child.stdout, child.stderr]) stream.setEncoding("utf8").on("data", text => {
        said += text;
        if (!begun && said.includes(begins)) {
            begun = true;
            most = MOST_MEMORY;
            within(seconds);
            if (windows) kept()("begin", child.pid, most).catch(() => {}); // (said where it's asked for the peak)
            else built = memories(child.pid); // What its processes had by then isn't the program's
        }
    });
    try {
        if (windows && child.pid) await kept()("hold", child.pid, most);
        else if (child.pid) watch = setInterval(async () => {
            const limit = most, before = await built; // (as it's asked: it may begin before `ps` answers)
            for (const [pid, has] of await memories(child.pid)) if (has - (before.get(pid) ?? 0) > limit) return stop(memory(limit));
        }, 250);
        const status = await ended;
        // One that is refused memory may end in any way of its own, or even go on
        if (windows && await kept()("peak", child.pid) > most * 0.95) over ??= memory(most);
        return { status, said: said.replace(/\r/g, ""), over };
    } finally {
        clearTimeout(late);
        clearInterval(watch);
    }
}
const gigabytes = bytes => `${bytes / 2 ** 30} GB`, memory = most => `${gigabytes(most)} of memory`;
