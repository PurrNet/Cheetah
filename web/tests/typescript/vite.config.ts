// The simulated TypeScript page test's project (web/tests/typescript.mjs): purr is the one the test names
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({ define: { "__TEST_DEV__": process.env.PURR_TEST_DEV === "1" }, plugins: [purr({ mode: process.env.PURR_TEST_DEV === "1" ? "debug" : "distribution", title: "typescript", maxPlayers: 4 })] });
