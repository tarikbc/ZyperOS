import path from "node:path";
import { readFileSync } from "node:fs";
import { cloudflareTest, readD1Migrations } from "@cloudflare/vitest-plugin";
import { defineConfig } from "vitest/config";

export default defineConfig(async () => {
  const migrations = await readD1Migrations(path.join(import.meta.dirname, "migrations"));
  // What a handheld's own log pack can hold, from its own files: test/log-secrets.test.js
  const LOG_LIMITS = ["src/logcap.h", "src/logpack.h", "sd/zyperos/launch.sh"].map(f => readFileSync(path.join(import.meta.dirname, "..", f), "utf8")).join("\n");
  return {
    plugins: [cloudflareTest({
      wrangler: { configPath: "./wrangler.test.toml" },
      miniflare: { bindings: { TEST_MIGRATIONS: migrations, LOG_LIMITS, ORIGIN: "https://zyperos.com" } },
    })],
    test: { setupFiles: ["./test/apply-migrations.js"] },
  };
});
