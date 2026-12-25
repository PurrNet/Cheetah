import react from "@vitejs/plugin-react";
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

// purr() builds the game into src/game when the dev server starts and on each save. Errors show over the page.
export default defineConfig({ plugins: [purr(), react()] });
