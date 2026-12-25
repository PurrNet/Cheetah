// C09_physics_2d conformance E2E project (web/tests/physics2d.mjs)
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({
    plugins: [purr({ title: "physics2d", tickRate: 60, maxPlayers: 4 })],
});
