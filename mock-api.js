// Mock of the device's HTTP API, for developing the web app without hardware.
// Run "npm run mock" and "npm run dev" in web/.
const http = require('http');

const port = 3000;
const bootTime = Date.now();

// Covers every state the web app shows. A null voltage means "no valid reading".
const mockBatteries = [
  { name: "Glanza", voltage: 12.7 },
  { name: "Starlet", voltage: 11.6 },
  { name: "R1200 GS", voltage: 13.4 },
  { name: "MX-5", voltage: 12.4 },
  { name: "Battery 5", voltage: 0.1 },
  { name: "Battery 6", voltage: 15.4 },
  { name: "Battery 7", voltage: null }
];

const COOLDOWN_MS = 30_000;

let chargingBatteryIndex = 0;
let lastSwitchTimestamp = 0;
let chargerEnabled = false;
let cooldownEndsAt = 0;

const cooldownRemainingMs = () => Math.max(0, cooldownEndsAt - Date.now());

// Adds a little noise, as a real sensor would.
const generateMockVoltages = () => mockBatteries.map(({ voltage }) =>
  voltage === null ? null : Number((voltage + Math.random() * 0.1 - 0.05).toFixed(3)));

const getMockApplicationJson = () => ({
  voltages: generateMockVoltages(),
  batteryConfig: mockBatteries.map(({ name }) => name),
  chargingBatteryIndex,
  lastSwitchTimestamp,
  chargerEnabled,
  chargerCooldownRemainingMs: cooldownRemainingMs(),
  relayReady: true
});

const sendJson = (res, value) => {
  res.setHeader('Content-Type', 'application/json');
  res.end(JSON.stringify(value));
};

const sendText = (res, status, text) => {
  res.statusCode = status;
  res.setHeader('Content-Type', 'text/plain');
  res.end(text);
};

const routes = {
  'GET /data': (req, res) => sendJson(res, getMockApplicationJson()),
  'GET /batteryVoltages': (req, res) => sendJson(res, generateMockVoltages()),
  'GET /chargeBattery': (req, res) => sendText(res, 200, String(chargingBatteryIndex)),

  'POST /chargeBattery': (req, res, params) => {
    const index = Number(params.get('index'));
    if (!Number.isInteger(index) || index < 1 || index > mockBatteries.length) {
      sendText(res, 400, 'Invalid battery index or relay selection failed.');
      return;
    }
    const startCooldown = cooldownRemainingMs() === 0 && (chargerEnabled || chargingBatteryIndex !== 0);
    chargerEnabled = false;
    if (startCooldown) {
      cooldownEndsAt = Date.now() + COOLDOWN_MS;
    }
    chargingBatteryIndex = index;
    lastSwitchTimestamp = Date.now() - bootTime;
    sendText(res, 200, `Selected charging battery: ${index}`);
  },

  'POST /charger': (req, res, params) => {
    const state = params.get('state');
    if (state !== 'on' && state !== 'off') {
      sendText(res, 400, 'State must be on or off.');
      return;
    }
    if (state === 'on' && cooldownRemainingMs() > 0) {
      const remainingSeconds = Math.ceil(cooldownRemainingMs() / 1000);
      sendText(res, 409, `Charger is cooling down (${remainingSeconds} s remaining).`);
      return;
    }
    if (state === 'on' && chargingBatteryIndex === 0) {
      sendText(res, 409, 'Select a battery and confirm MCP23017 availability before enabling the charger.');
      return;
    }
    chargerEnabled = state === 'on';
    sendText(res, 200, chargerEnabled ? 'Charger supply enabled.' : 'Charger supply disabled.');
  },

  'POST /formatSD': (req, res) => sendText(res, 200, 'Mock SD card format successful.'),

  'POST /update': (req, res) => {
    req.resume();
    req.on('end', () => sendText(res, 200, 'Mock firmware upload successful.'));
  }
};

const server = http.createServer((req, res) => {
  const url = new URL(req.url, `http://localhost:${port}`);
  const route = routes[`${req.method} ${url.pathname}`];
  if (route) {
    route(req, res, url.searchParams);
  } else {
    sendText(res, 404, 'Not found');
  }
});

server.listen(port, () => {
  console.log(`Mock API listening on http://localhost:${port}`);
});
