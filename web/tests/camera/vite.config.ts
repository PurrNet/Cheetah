// The pointer-aiming test's project (web/tests/camera.mjs): purr is the one the test names
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({ plugins: [purr({ title: "camera", maxPlayers: 2 })] });
