// A car on Physics3D.WheelCollider, played in a browser (web/tests/wheels.mjs).
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({ plugins: [purr({ title: "wheels", maxPlayers: 2 })] });
