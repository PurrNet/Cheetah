import { defineConfig } from "vite";
import purr from "@purrnet/vite";

// purr() lowers the simulated TypeScript (src/arena.ts) into Purr and compiles it to WebAssembly in src/game/.
export default defineConfig({
    plugins: [purr({ title: "PurrNet 3D Arena", maxPlayers: 8 })],
});
