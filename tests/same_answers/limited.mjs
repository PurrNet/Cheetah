// Runs a program that no one wrote by hand, which may ask for more and more memory or never end: 1 GB a process and
// 20 seconds, two of them at once. One that goes over is stopped with all it started, and what it went over is said.
import { spawn } from "node:child_process";

export const MOST_MEMORY = 2 ** 30, MOST_SECONDS = 20;
const AT_ONCE = 2, TO_BUILD = 300; // Seconds, of what comes before the program itself
const windows = process.platform === "win32";

// Windows holds a job to a limit itself: a process that goes over gets no more memory. What Node has no call for is asked
// of one PowerShell: `hold <pid>`, `peak <pid>` (the most a process of it had, and it's let go) and `stop <pid>`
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
    [DllImport("kernel32")] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32")] static extern bool TerminateJobObject(IntPtr job, uint code);
    [DllImport("kernel32")] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr handle);
    static ulong Ask(string what, int pid, ulong most, Dictionary<int, IntPtr> jobs)
    {
        var limits = new Limits();
        int size = Marshal.SizeOf(typeof(Limits));
        IntPtr job;
        if (what == "hold")
        {
            job = CreateJobObject(IntPtr.Zero, null);
            limits.Flags = 0x2000 | 0x100; // All of it ends with the job, and so many bytes a process
            limits.Memory = (UIntPtr)most;
            IntPtr process = OpenProcess(0x101, false, pid);
            bool held = SetInformationJobObject(job, 9, ref limits, size) && AssignProcessToJobObject(job, process);
            CloseHandle(process);
            jobs[pid] = job;
            return held ? 1u : 0u;
        }
        if (!jobs.TryGetValue(pid, out job)) return 0;
        if (what == "stop") return TerminateJobObject(job, 1) ? 1u : 0u;
        QueryInformationJobObject(job, 9, ref limits, size, IntPtr.Zero);
        CloseHandle(job);
        jobs.Remove(pid);
        return (ulong)limits.Peak;
    }
    public static void Run(ulong most)
    {
        var jobs = new Dictionary<int, IntPtr>();
        Console.WriteLine("ready");
        for (string line; (line = Console.ReadLine()) != null;)
        {
            string[] parts = line.Split(' ');
            Console.WriteLine(Ask(parts[0], int.Parse(parts[1]), most, jobs));
        }
    }
}
'@
[Keeper]::Run(${MOST_MEMORY})`;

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
    const gone = why => { while (waiting.length) answered().fail(Error(`PowerShell, which holds generated programs to ${MOST_MEMORY / 2 ** 30} GB, ${why}\n${wrong}`)); };
    child.on("error", e => gone(`doesn't start: ${e.message}`));
    child.on("close", code => gone(`ended with ${code}`));
    child.stdin.on("error", () => {}).unref();
    const answer = () => new Promise((done, fail) => {
        for (const one of [child, child.stdout]) one.ref();
        waiting.push({ done, fail });
    });
    const ready = answer();
    return keeper = async (what, pid) => {
        await ready;
        child.stdin.write(`${what} ${pid}\n`);
        return Number(await answer());
    };
}

// Elsewhere: the memory of each process of its group, asked a few times a second
const largest = group => new Promise(done => {
    const ps = spawn("ps", ["-A", "-o", "pgid=,rss="]);
    let said = "";
    ps.stdout.setEncoding("utf8").on("data", text => { said += text; });
    ps.on("error", () => done(0));
    ps.on("close", () => done(Math.max(0, ...said.split("\n").map(line => line.trim().split(/\s+/).map(Number)).filter(([its]) => its === group).map(([, kb]) => kb * 1024))));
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
    let said = "", over = null, late, watch, begun = false;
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
    const within = most => {
        clearTimeout(late);
        late = setTimeout(stop, most * 1000, `${most} seconds`);
    };
    within(begins ? TO_BUILD : seconds);
    for (const stream of [child.stdout, child.stderr]) stream.setEncoding("utf8").on("data", text => {
        said += text;
        if (begins && !begun && said.includes(begins)) {
            begun = true;
            within(seconds);
        }
    });
    try {
        if (windows && child.pid) await kept()("hold", child.pid);
        else if (child.pid) watch = setInterval(async () => { if (await largest(child.pid) > MOST_MEMORY) await stop(memory); }, 250);
        const status = await ended;
        // One that is refused memory may end in any way of its own, or even go on
        if (windows && await kept()("peak", child.pid) > MOST_MEMORY * 0.95) over ??= memory;
        return { status, said: said.replace(/\r/g, ""), over };
    } finally {
        clearTimeout(late);
        clearInterval(watch);
    }
}
const memory = `${MOST_MEMORY / 2 ** 30} GB of memory`;
