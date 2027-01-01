import { readFileSync } from "node:fs";
import { join } from "node:path";
import type { Plugin, PluginOption } from "vite";
import type { PurrOptions } from "./index.js";
import ts from "@typescript/typescript6";
import { originOf, type Origin } from "./lower/out.js";
import type { Settings } from "./lower/index.js";

/** Read the plugin as vite build would, including nested lists and promises of plugins. */
export async function configuredOptions(root: string): Promise<{ options: PurrOptions; file?: string }> {
    const { loadConfigFromFile } = await import("vite");
    const loaded = await loadConfigFromFile({ command: "build", mode: "production" }, undefined, root);
    if (!loaded) return { options: {} };
    for (const plugin of await pluginsOf(loaded.config.plugins)) {
        if (plugin.name === "@purrnet/vite") return {
            options: (plugin.api as { options?: PurrOptions } | undefined)?.options ?? {},
            file: loaded.path,
        };
    }
    return { options: {} };
}

async function pluginsOf(option: PluginOption): Promise<Plugin[]> {
    const plugin = await option;
    if (Array.isArray(plugin)) return (await Promise.all(plugin.map(pluginsOf))).flat();
    return plugin ? [plugin as Plugin] : [];
}

/** The config's own line of each of the simulation's settings. A computed setup can have no unique source. */
export function settingOrigins(file: string | false | undefined, overrides?: Partial<Settings>): (key: string) => Origin | null {
    let setup: ts.ObjectLiteralExpression | null | undefined;
    return key => {
        if (!file || !SETTINGS.has(key) || overrides?.[key as keyof Settings] !== undefined) return null;
        if (setup === undefined) setup = setupOf(file) ?? null;
        // A later spread or computed property could replace the value.
        for (const prop of setup ? [...setup.properties].reverse() : []) {
            if (!prop.name || ts.isComputedPropertyName(prop.name)) return null;
            if ((ts.isIdentifier(prop.name) || ts.isStringLiteral(prop.name)) && prop.name.text === key) return originOf(prop.name);
        }
        return null;
    };
}

const SETTINGS = new Set(["title", "pixels", "tickRate", "maxPlayers", "timeout", "lateJoiners", "lateJoinLimit", "maxRewind", "prediction", "predictionRange", "earlyInputs", "hostMigration", "propagateOwnership"]);

/** What `prediction` takes, Purr's Prediction. */
export const PREDICTIONS: readonly unknown[] = ["rollback", "delay", "owned"];

/** What `lateJoiners` takes, Purr's LateJoiners. */
export const LATE_JOINERS: readonly unknown[] = ["checked", "always-checked", "never-checked"];

/** Whether `predictionRange` can be this: a number Purr reads as one, which it holds in 32 bits. */
export function isRange(value: unknown): boolean {
    return typeof value === "number" && Math.fround(value) > 0 && Number.isFinite(Math.fround(value));
}

/** The options the config's one call of purr() is written with. */
function setupOf(file: string): ts.ObjectLiteralExpression | undefined {
    let text: string;
    try { text = readFileSync(file, "utf8"); } catch { return; }
    const source = ts.createSourceFile(file, text, ts.ScriptTarget.Latest, true);
    const names = new Set<string>();
    for (const stmt of source.statements) {
        if (ts.isImportDeclaration(stmt) && ts.isStringLiteral(stmt.moduleSpecifier) &&
            stmt.moduleSpecifier.text === "@purrnet/vite" && stmt.importClause?.name) {
            names.add(stmt.importClause.name.text);
        }
    }
    const calls: ts.CallExpression[] = [];
    function visit(node: ts.Node): void {
        if (ts.isCallExpression(node) && ts.isIdentifier(node.expression) && names.has(node.expression.text)) calls.push(node);
        ts.forEachChild(node, visit);
    }
    visit(source);
    if (calls.length !== 1) return;
    const arg = calls[0]!.arguments[0];
    return arg && ts.isObjectLiteralExpression(arg) ? arg : undefined;
}

/** Only settings shared by the browser and server belong in the simulation. */
export function simulationSettings(root: string, options: Partial<Settings>, defaults: Partial<Settings> = {}): Settings {
    let title = options.title ?? defaults.title;
    if (title === undefined) {
        try {
            title = String(JSON.parse(readFileSync(join(root, "package.json"), "utf8")).name ?? "");
        } catch {
            title = "";
        }
    }
    const pixels = options.pixels ?? defaults.pixels;
    const tickRate = options.tickRate ?? defaults.tickRate;
    const maxPlayers = options.maxPlayers ?? defaults.maxPlayers;
    const timeout = options.timeout ?? defaults.timeout;
    const lateJoiners = options.lateJoiners ?? defaults.lateJoiners;
    const lateJoinLimit = options.lateJoinLimit ?? defaults.lateJoinLimit;
    if (lateJoinLimit !== undefined && lateJoiners !== undefined && lateJoiners !== "checked") {
        throw new Error(`purr: lateJoinLimit needs lateJoiners: "checked". Remove it, as "${lateJoiners}" ${lateJoiners === "always-checked" ? "has no time limit" : "checks nothing"}`);
    }
    const maxRewind = options.maxRewind ?? defaults.maxRewind;
    const prediction = options.prediction ?? defaults.prediction;
    const predictionRange = options.predictionRange ?? defaults.predictionRange;
    if (predictionRange !== undefined && prediction !== undefined && prediction !== "rollback") {
        throw new Error(`purr: predictionRange needs prediction: "rollback". Remove it, as "${prediction}" ${prediction === "delay" ? "predicts nothing" : "predicts what the player owns, wherever it is"}`);
    }
    const earlyInputs = options.earlyInputs ?? defaults.earlyInputs;
    if (earlyInputs && prediction !== undefined && prediction !== "rollback") {
        throw new Error(`purr: earlyInputs needs prediction: "rollback". Remove it, as "${prediction}" doesn't predict what other players do`);
    }
    const hostMigration = options.hostMigration ?? defaults.hostMigration;
    const propagateOwnership = options.propagateOwnership ?? defaults.propagateOwnership;
    return {
        title: title || "game",
        ...(pixels !== undefined ? { pixels } : {}),
        ...(tickRate !== undefined ? { tickRate } : {}),
        ...(maxPlayers !== undefined ? { maxPlayers } : {}),
        ...(timeout !== undefined ? { timeout } : {}),
        ...(lateJoiners !== undefined ? { lateJoiners } : {}),
        ...(lateJoinLimit !== undefined ? { lateJoinLimit } : {}),
        ...(maxRewind !== undefined ? { maxRewind } : {}),
        ...(prediction !== undefined ? { prediction } : {}),
        ...(predictionRange !== undefined ? { predictionRange } : {}),
        ...(earlyInputs !== undefined ? { earlyInputs } : {}),
        ...(hostMigration !== undefined ? { hostMigration } : {}),
        ...(propagateOwnership !== undefined ? { propagateOwnership } : {}),
    };
}
