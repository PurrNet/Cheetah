// The match whose door is checked (web/tests/auth.mjs): purr is the one the test names
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({ plugins: [purr({ title: "door", maxPlayers: 4, authenticator: "./src/auth.ts" })] });
