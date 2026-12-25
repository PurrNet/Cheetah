import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({
    plugins: [purr({ title: "PurrNet Pixi Crates", maxPlayers: 4 })],
});
