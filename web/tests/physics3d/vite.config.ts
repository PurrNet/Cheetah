// 3D Physics (Box3D) conformance E2E test project (web/tests/physics3d.mjs).
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({ plugins: [purr({ title: "physics3d", maxPlayers: 2 })] });
