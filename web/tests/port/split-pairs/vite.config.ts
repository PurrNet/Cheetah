import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({
  plugins: [purr({ pixels: true })],
});
