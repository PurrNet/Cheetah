import assert from "node:assert/strict";
import { mkdtempSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { simulationIdentity } from "./identity.mjs";
import { verifier } from "./verify.mjs";

// Model an available private replay service on loopback. The real
// dashboard does not enable uploads. These switches are never client headers.
export async function provision(site, project, settings, optOut, latePlayer) {
    // The website uses extensionless TypeScript imports. Use its own loader
    // for this module graph without installing a hook in the test process.
    const manifest = pathToFileURL(resolve(site, "package.json"));
    const { tsImport } = createRequire(manifest)("tsx/esm/api");
    const { prepareReplay, resumeReplay } = await tsImport("./src/lib/server/consensus-replay.ts",
        { parentURL: manifest.href, tsconfig: false });
    const build = simulationIdentity(project.copy);
    const projectId = "trial";
    const policy = { projectId, independentReplay: !optOut, uploadsAvailable: true };
    const current = async () => policy;
    const { players, ticks, seed } = settings;
    const dir = mkdtempSync(join(project.work, "routed-"));
    const room = { projectId, name: "two-editors", build, seed, players, ticks };
    let job = prepareReplay(room, policy, dir);
    const archive = job?.archive;
    let worker, player;
    return {
        build, archive,
        started() {
            assert.equal(!!job, !optOut);
            assert.equal(job?.status ?? "unverified", "unverified");
            assert.ok(!worker && !readdirSync(dir).length);
        },
        // Called only after the relay and players have exited. Verification
        // cannot depend on the result line, masks, client reports or snapshots.
        async complete() {
            if (optOut) {
                assert.equal(job, null);
                assert.deepEqual(readdirSync(dir), []);
                return null;
            }
            assert.equal(job.status, "unverified");
            assert.deepEqual(await job.attempt(current, async () => null), { status: "unverified", reason: "build" });
            // Drop all transient retry state. Only the private provisioning
            // data and sealed files are available to the replacement reader.
            job = resumeReplay(room, archive);
            assert.ok(job && !("archive" in job));
            player = await latePlayer?.();
            if (latePlayer) assert.equal(player.build, build);
            worker = verifier(project, settings, archive, player);
            assert.equal(worker.build, build, "The late build must match the registered simulation");
            assert.equal(job.status, "unverified", "Having a build alone must not validate the outcome");
            let replayed, runs = 0;
            const lookup = async (tenant, requested) => {
                assert.equal(tenant, projectId);
                assert.equal(requested, build);
                return {
                    projectId, build: worker.build, sha256: worker.sha256,
                    replay: async (record, decisions) => {
                        assert.equal(job.status, "unverified");
                        ++runs;
                        replayed = await worker.replay(record, decisions);
                        const { state, hashes } = replayed;
                        return { applied: state.applied, finished: state.finished,
                            hash: hashes.readBigUInt64LE(hashes.length - 8).toString(16).padStart(16, "0") };
                    },
                };
            };
            const outcome = await job.attempt(current, lookup);
            assert.equal(outcome.status, "verified", "Replay failed: " + outcome.reason);
            assert.deepEqual(await job.attempt(current, lookup), outcome);
            assert.equal(runs, 1);
            if (player) {
                const { readRecording } = await import(pathToFileURL(resolve(site, "static/recordings-viewer/purrrec.js")));
                const rec = await readRecording(replayed.recording);
                assert.equal(rec.checksumErrors, 0);
                assert.equal(rec.header.recordingId, archive.id);
                assert.equal(rec.header.labels.build, build);
                assert.equal(rec.lastTick, replayed.state.applied - 1);
                writeFileSync(join(project.work, "race.purrrec"), replayed.recording);
            }
            return { worker, replayed, outcome };
        },
        dispose() {
            try { worker?.dispose(); }
            finally {
                try { player?.dispose(); } finally { rmSync(dir, { recursive: true, force: true }); }
            }
        },
    };
}
