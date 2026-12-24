import { readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { gzipSync } from 'node:zlib';
import react from '@vitejs/plugin-react';
import { defineConfig, type Plugin } from 'vite';

// PlatformIO packs this directory into the LittleFS image.
const outDir = resolve(import.meta.dirname, '../data');

// Set DEVICE_URL (e.g. http://192.168.1.50) to develop against a real device.
const deviceUrl = process.env.DEVICE_URL ?? 'http://localhost:3000';
const apiEndpoints = ['/data', '/chargeBattery', '/charger', '/formatSD', '/update'];

// Keep only gzipped files: flash space is limited, and ESPAsyncWebServer serves
// "<file>.gz" with the right headers when "<file>" does not exist.
const gzipOutput = (): Plugin => ({
  name: 'gzip-output',
  apply: 'build',
  closeBundle() {
    for (const entry of readdirSync(outDir, { recursive: true, withFileTypes: true })) {
      if (!entry.isFile()) continue;
      const path = join(entry.parentPath, entry.name);
      writeFileSync(`${path}.gz`, gzipSync(readFileSync(path), { level: 9 }));
      rmSync(path);
    }
  },
});

export default defineConfig({
  plugins: [react(), gzipOutput()],
  build: {
    outDir,
    emptyOutDir: true,
  },
  server: {
    proxy: Object.fromEntries(
      apiEndpoints.map((endpoint) => [endpoint, { target: deviceUrl, changeOrigin: true }]),
    ),
  },
});
