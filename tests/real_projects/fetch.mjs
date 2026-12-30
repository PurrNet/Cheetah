// Gets a project of projects.json from its public repository at its pinned commit, into a folder of its own outside this
// one. What comes is data: git runs nothing of it (no hooks, filters, submodules or links), sends no credentials, and
// takes only the kinds of file the front end reads.

import { existsSync, mkdirSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { run } from "../../tools/test_program.mjs";

const nothing = process.platform === "win32" ? "NUL" : "/dev/null";
const env = {
    GIT_CONFIG_GLOBAL: nothing, GIT_CONFIG_SYSTEM: nothing, GIT_TERMINAL_PROMPT: "0", GIT_LFS_SKIP_SMUDGE: "1", GIT_ASKPASS: "",
    GIT_DIR: undefined, GIT_WORK_TREE: undefined, GIT_INDEX_FILE: undefined,
};
const settings = ["core.hooksPath=" + nothing, "core.symlinks=false", "core.longpaths=true", "core.autocrlf=false", "credential.helper=",
    "protocol.allow=never", "protocol.https.allow=always", "filter.lfs.smudge=", "filter.lfs.required=false", "advice.detachedHead=false", "gc.auto=0"];

/** Something couldn't be had: its site didn't answer, or no longer has it. What needs it isn't measured, and that is no failure. */
export class Away extends Error {}

/** What is at `url`, tried three times */
export async function download(url, pause = 4000) {
    for (let tries = 1; ; tries++) {
        let why;
        try {
            const got = await fetch(url, { signal: AbortSignal.timeout(300_000) });
            if (got.ok) return Buffer.from(await got.arrayBuffer());
            why = got.status;
        } catch (failed) {
            why = failed.cause?.message ?? failed.message;
        }
        if (why === 404) throw new Error(`${url}: there's no such file`); // The address is wrong
        if (tries === 3) throw new Away(`${url}: ${why}`);
        await new Promise((next) => setTimeout(next, tries * pause));
    }
}

/** The folder that holds `project` as its repository has it at the pinned commit. `kinds`: the patterns of files to take, all without. */
export async function fetchProject(project, sources, kinds) {
    if (!/^[0-9a-f]{40}$/.test(project.commit)) throw new Error(`${project.id}: \`commit\` is a full 40-character hash, not ${project.commit}`);
    if (!project.from.startsWith("https://")) throw new Error(`${project.id}: \`from\` is an https address, not ${project.from}`);
    const under = project.folder && project.folder !== "." ? `/${project.folder}` : "";
    const place = join(sources, `${project.id.replaceAll("/", "-")}@${project.commit.slice(0, 12)}`);
    if (existsSync(join(place, ".fetched"))) return join(place, project.folder ?? ".");
    const making = `${place}.part`;
    rmSync(making, { recursive: true, force: true });
    mkdirSync(making, { recursive: true });
    const git = async (words, seconds) => {
        const ran = await run("git", [...settings.flatMap((one) => ["-c", one]), ...words], { what: `git ${words[0]} for ${project.id}`, cwd: making, env, seconds });
        if (ran.why) throw new Error(`${project.id}: ${ran.why}\n${ran.out.slice(-800)}`);
    };
    await git(["init", "-q"], 30);
    // (Also what a shared folder of the repository's holds, as `also` names it)
    const patterns = [`${under}/`, ...(project.also ?? []).map((one) => `/${one}`)].flatMap((at) => (kinds ? kinds.map((kind) => `${at}**/${kind}`) : [at === "/" ? "/*" : at]));
    await git(["sparse-checkout", "set", "--no-cone", ...patterns, ...(project.without ?? []).map((one) => `!${under}/${one}`)], 30);
    for (let tries = 1; ; tries++) {
        try {
            await git(["fetch", "-q", "--depth", "1", "--no-tags", "--filter=blob:none", project.from, project.commit], 300);
            // What the checkout lacks is asked of this address
            await git(["config", "remote.origin.url", project.from], 30);
            await git(["config", "remote.origin.promisor", "true"], 30);
            await git(["config", "remote.origin.partialclonefilter", "blob:none"], 30);
            await git(["checkout", "-q", "FETCH_HEAD"], 600);
            break;
        } catch (failed) {
            if (/No space left|unable to (?:write|create)|cannot create/i.test(failed.message)) throw failed; // This machine's fault
            if (tries === 3) throw new Away(failed.message);
            await new Promise((next) => setTimeout(next, tries * 4000));
        }
    }
    writeFileSync(join(making, ".fetched"), `${project.from} ${project.commit}\n`);
    renameSync(making, place);
    return join(place, project.folder ?? ".");
}
