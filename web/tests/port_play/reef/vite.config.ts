// The ported game's page, and one that has the game as it was (web/tests/port_play.mjs)
import purr from "@purrnet/vite";
import { defineConfig } from "vite";

export default defineConfig({
    plugins: [purr({ mode: "distribution", title: "reef", maxPlayers: 4, pixels: true, predictionRange: 700 })],
    build: { rollupOptions: { input: ["index.html", "before.html"] } },
});
