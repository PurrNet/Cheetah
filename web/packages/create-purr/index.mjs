#!/usr/bin/env node
// npm create purr [folder]: a new Vite + TypeScript project with a PurrNet Cheetah game in it, drawn with Three.js or with
// what `--renderer` names. A project is the folders `renderers` gives it: the page that draws
// the game, then the game itself without the files the page has its own of, then what every project has (the Invite
// button, purrnet.dev's publish-game.mjs for `npm run share`, and what coding tools read). The 3D game is template-3d/ and the 2D one
// template-2d/, whatever draws them. Its package.json is written here, with the versions of this release's packages.
//
//   npm create purr@latest my-game
//   npm create purr@latest my-game -- --renderer phaser
//   cd my-game && npm install && npm run dev
//
// `--packages <folder>` links the packages of a checkout (file:) in place of the released ones: the Cheetah-Web
// checkout's root, or the PurrNet Cheetah repository (its web/ folder, or its root). The project then installs them as
// copies whatever npm command is run in it (.npmrc's install-links): a link would find their own dependencies in the
// checkout, which has none installed.

import { cpSync, existsSync, readdirSync, readFileSync, renameSync, writeFileSync } from "node:fs";
import { basename, join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const here = fileURLToPath(new URL(".", import.meta.url));
const own = JSON.parse(readFileSync(join(here, "package.json"), "utf8"));

const three = { dependencies: { three: "^0.188.0" }, devDependencies: { "@types/three": "^0.188.0" } };
/** What each --renderer's project is made of: its templates, our packages for it, and what it takes from npm. */
const renderers = {
    three: { says: "3D, with Three.js", templates: ["template-three", "template-3d", "template-common"], packages: ["three"], ...three },
    r3f: { says: "3D, with React Three Fiber", templates: ["template-r3f", "template-3d", "template-common"], packages: ["r3f", "three"], page: "App.tsx",
        dependencies: { "@react-three/fiber": "^9.8.2", react: "^19.3.1", "react-dom": "^19.3.1", ...three.dependencies },
        devDependencies: { "@types/react": "^19.3.4", "@types/react-dom": "^19.3.0", "@vitejs/plugin-react": "^6.4.0", ...three.devDependencies } },
    babylon: { says: "3D, with Babylon.js", templates: ["template-babylon", "template-3d", "template-common"], packages: ["babylon"], dependencies: { "@babylonjs/core": "^9.40.0" } },
    pixi3d: { says: "3D, with PixiJS 3D", templates: ["template-pixi3d", "template-3d", "template-common"], packages: ["pixi3d"],
        dependencies: { "@pixi/3d": "^0.2.1", "pixi.js": "^8.24.0" } },
    pixi: { says: "2D, with PixiJS", templates: ["template-pixi", "template-2d", "template-common"], packages: ["pixi"], dependencies: { "pixi.js": "^8.24.0" } },
    phaser: { says: "2D, with Phaser", templates: ["template-phaser", "template-2d", "template-common"], packages: ["phaser"], dependencies: { phaser: "^4.3.0" } },
};
const choices = Object.entries(renderers).map(([name, { says }]) => `  ${name.padEnd(8)} ${says}${name === "three" ? " (the default)" : ""}`).join("\n");

const args = process.argv.slice(2);
let folder = null;
let packages = null;
let renderer = renderers.three;
for (let i = 0; i < args.length; i++) {
    if (args[i] === "--packages") packages = args[++i];
    else if (args[i] === "--renderer") {
        const named = args[++i];
        if (!Object.hasOwn(renderers, named ?? "")) {
            fail(`${named === undefined ? "--renderer needs what draws the game" : `--renderer ${named} isn't one there is`}. It takes one of:\n${choices}`);
        }
        renderer = renderers[named];
    } else if (args[i] === "--help" || args[i] === "-h") {
        console.log("npm create purr [folder] [-- --renderer <name>]: creates a PurrNet Cheetah game (Vite, TypeScript).\n" +
            `What draws it:\n${choices}`);
        process.exit(0);
    } else if (args[i].startsWith("-")) {
        fail(`unknown option ${args[i]}. Pass a folder name, like \`npm create purr my-game\`.`);
    } else if (folder === null) folder = args[i];
    else fail(`pass one folder, not both ${folder} and ${args[i]}`);
}
folder = resolve(folder ?? "purr-game");
const name = basename(folder).toLowerCase().replace(/[^a-z0-9-~._]+/g, "-").replace(/^[-._]+/, "") || "purr-game";
if (existsSync(folder) && readdirSync(folder).length) {
    fail(`${folder} isn't empty. Pick a new folder, like \`npm create purr ${name}-2\`.`);
}
if (packages !== null) {
    // The Cheetah-Web checkout's root and the repository's web/ hold packages/ alike; the repository's root holds web/
    const given = resolve(packages);
    packages = [given, join(given, "web")].find(at => existsSync(join(at, "packages", "three", "package.json"))) ?? null;
    if (packages === null) {
        fail(`--packages takes a checkout's folder of packages: one with packages/three/package.json in it (the ` +
            `Cheetah-Web checkout's root, or web/ of the PurrNet Cheetah repository). ${given} has no ` +
            `packages/three/package.json, nor web/packages/three/package.json.`);
    }
}

// On Windows, Node 24's native copy crashes the process in a folder named like "café", and fails to write over a file in
// one. With a filter it copies in JS, and a file that's there already, the page's own, is left
for (const template of renderer.templates) cpSync(join(here, template), folder, { recursive: true, force: false, filter: () => true });
renameSync(join(folder, "_gitignore"), join(folder, ".gitignore")); // npm leaves a package's .gitignore out
const title = basename(folder);
for (const file of ["index.html"]) {
    const path = join(folder, file);
    writeFileSync(path, readFileSync(path, "utf8").replaceAll("{{title}}", title.replace(/["<>&\\]/g, "")));
}

const ours = package_ => packages !== null
    ? `file:${relative(folder, resolve(packages, "packages", package_)).split("\\").join("/")}`
    : `^${own.version}`;
writeFileSync(join(folder, "package.json"), JSON.stringify({
    name,
    private: true,
    version: "0.0.0",
    type: "module",
    scripts: {
        dev: "vite",
        // vite build builds the game first, which writes src/game: the page's types are checked against it after
        build: "vite build && tsc",
        preview: "vite preview",
        // The title goes through a shell: letters, digits and spaces of the folder's name
        share: `npm run build && node publish-game.mjs dist --title "${title.replace(/[^\p{L}\p{N} _-]+/gu, " ").trim() || name}"`,
    },
    dependencies: {
        "@purrnet/cheetah": ours("cheetah"),
        ...Object.fromEntries(renderer.packages.map(name => [`@purrnet/${name}`, ours(name)])),
        ...renderer.dependencies,
    },
    devDependencies: {
        "@purrnet/vite": ours("vite"),
        ...renderer.devDependencies,
        typescript: "^7.0.2",
        vite: "^8.4.0",
    },
}, null, 2) + "\n");

// The checkout's packages as copies, at every npm install in the project (`npm i -D <package>` too): linked, they'd
// look for their own dependencies (magic-string, TypeScript's) in the checkout and not find them
if (packages !== null) writeFileSync(join(folder, ".npmrc"), "install-links=true\n");

const shownFolder = relative(process.cwd(), folder) || ".";
console.log(`Created a PurrNet Cheetah game in ${shownFolder}. To play it:\n\n  cd ${shownFolder}\n  npm install\n  npm run dev\n\nTo play it with others, get a link to send:\n\n  npm run share\n\n` +
    `The game is in src/runner.ts. The page that shows it is src/${renderer.page ?? "main.ts"}.\n\n` +
    "Docs: https://purrnet.dev/docs/cheetah\nMCP server: https://purrnet.dev/api/mcp (notes for coding agents are in AGENTS.md)");

function fail(message) {
    console.error(`create-purr: ${message}`);
    process.exit(1);
}
