import react from '@vitejs/plugin-react';
import { defineConfig } from 'vite';

// Set DEVICE_URL (e.g. http://192.168.1.50) to develop against a real device.
const deviceUrl = process.env.DEVICE_URL ?? 'http://localhost:3000';
const apiEndpoints = ['/data', '/batteryName', '/chargeBattery', '/chargeMode', '/chargerOverride', '/batteryVoltageHistory', '/deviceLogs', '/update'];

// The output in dist/ is compressed and embedded in the firmware by ../embed_web.py.
export default defineConfig({
  plugins: [react()],
  server: {
    proxy: Object.fromEntries(
      apiEndpoints.map((endpoint) => [endpoint, { target: deviceUrl, changeOrigin: true }]),
    ),
  },
});
