// The 3D Arena E2E multiplayer conformance project (web/tests/arena.mjs): purr is the one the test names
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({ plugins: [purr({ title: "arena", maxPlayers: 4 })] });
