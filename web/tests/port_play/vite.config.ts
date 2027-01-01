// The ported game's page, and one that has the game as it was (web/tests/port_play.mjs)
import purr from "@purrnet/vite";
import { defineConfig } from "vite";

export default defineConfig({
    plugins: [purr({ mode: "distribution", title: "rally", maxPlayers: 4 })],
    build: { rollupOptions: { input: ["index.html", "before.html"] } },
});
