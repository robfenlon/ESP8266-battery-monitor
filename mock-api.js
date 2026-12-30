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
const DISCONNECT_DELAY_MS = 30_000;
const ROTATION_INTERVAL_MS = 12 * 60 * 60 * 1000;

let chargingBatteryIndex = 0;
let lastSwitchTimestamp = 0;
let chargerOverrideOff = false;
let cooldownEndsAt = 0;
let chargingMode = 'manual';
let lastRotationAt = Date.now();

const cooldownRemainingMs = () => Math.max(0, cooldownEndsAt - Date.now());
const nextRotationRemainingMs = () =>
  chargingMode === 'auto' ? Math.max(0, lastRotationAt + ROTATION_INTERVAL_MS - Date.now()) : 0;

const getRotationOrder = () => {
  const start = chargingBatteryIndex > 0 ? chargingBatteryIndex - 1 : 0;
  const order = [];
  for (let step = 0; step < mockBatteries.length; step++) {
    const i = (start + step) % mockBatteries.length;
    const v = mockBatteries[i].voltage;
    if (v !== null && v >= 6.0) order.push(i + 1);
  }
  return order;
};

const selectBattery = (index) => {
  if (cooldownRemainingMs() === 0 && chargingBatteryIndex !== 0) cooldownEndsAt = Date.now() + COOLDOWN_MS;
  chargingBatteryIndex = index;
  lastSwitchTimestamp = Date.now() - bootTime;
  lastRotationAt = Date.now();
};

// Simpler than RelayController::updateAutoMode: mock batteries never change, so only a
// battery that was disconnected when it was selected needs to be left.
const updateAutoMode = () => {
  if (chargingMode !== 'auto') return;
  const order = getRotationOrder();
  const next = order.find((index) => index !== chargingBatteryIndex);
  const disconnected = !order.includes(chargingBatteryIndex) && Date.now() - lastRotationAt >= DISCONNECT_DELAY_MS;
  const rotationDue = Date.now() - lastRotationAt >= ROTATION_INTERVAL_MS;
  if (next && (chargingBatteryIndex === 0 || disconnected || rotationDue)) selectBattery(next);
};

// Adds a little noise, as a real sensor would.
const generateMockVoltages = () => mockBatteries.map(({ voltage }) =>
  voltage === null ? null : Number((voltage + Math.random() * 0.1 - 0.05).toFixed(3)));

const isChargerEnabled = () => !chargerOverrideOff && chargingBatteryIndex > 0 && cooldownRemainingMs() === 0;

const getMockApplicationJson = () => ({
  voltages: generateMockVoltages(),
  batteryConfig: mockBatteries.map(({ name }) => name),
  chargingBatteryIndex,
  lastSwitchTimestamp,
  chargerEnabled: isChargerEnabled(),
  chargerOverrideOff,
  chargerCooldownRemainingMs: cooldownRemainingMs(),
  chargingMode,
  nextRotationRemainingMs: nextRotationRemainingMs(),
  rotationOrder: getRotationOrder(),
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

const getMockVoltageHistory = (index, since) => {
  const battery = mockBatteries[index - 1];
  if (battery.voltage === null || battery.voltage < 2) return { batteryIndex: index, samples: [] };

  const now = Math.floor(Date.now() / 900_000) * 900;
  const samples = [];
  for (let step = 30 * 24 * 4; step >= 0; step--) {
    const timestamp = now - step * 900;
    if (timestamp < since) continue;
    const daysAgo = step / (24 * 4);
    const drift = Math.sin(step / 170) * 0.18 + Math.sin(step / 37) * 0.035;
    const slowDischarge = daysAgo * 0.003;
    samples.push({ timestamp, voltage: Number((battery.voltage + drift - slowDischarge).toFixed(3)) });
  }
  return { batteryIndex: index, samples };
};

const routes = {
  'GET /data': (req, res) => {
    updateAutoMode();
    sendJson(res, getMockApplicationJson());
  },
  'GET /batteryVoltages': (req, res) => sendJson(res, generateMockVoltages()),
  'GET /batteryVoltageHistory': (req, res, params) => {
    const index = Number(params.get('index'));
    if (!Number.isInteger(index) || index < 1 || index > mockBatteries.length) {
      sendText(res, 404, 'Battery index out of range.');
      return;
    }
    const sinceParam = params.get('since');
    if (sinceParam !== null && (!/^\d{1,10}$/.test(sinceParam) || Number(sinceParam) > 0xFFFFFFFF)) {
      sendText(res, 400, 'Invalid since timestamp.');
      return;
    }
    sendJson(res, getMockVoltageHistory(index, Number(sinceParam ?? 0)));
  },
  'GET /historyStorage': (req, res) => sendJson(res, { usedBytes: 18240, capacityBytes: 750 * 1024 }),
  'GET /chargeBattery': (req, res) => sendText(res, 200, String(chargingBatteryIndex)),

  'POST /batteryName': (req, res, params) => {
    const index = Number(params.get('index'));
    const name = (params.get('name') ?? '')
      .trim()
      .replaceAll('"', "'")
      .replaceAll('\\', '/')
      .replaceAll('\n', ' ')
      .replaceAll('\r', ' ');
    if (!Number.isInteger(index) || index < 1 || index > mockBatteries.length || name.length === 0 || name.length > 32) {
      sendText(res, 400, 'Battery index or name is invalid.');
      return;
    }
    mockBatteries[index - 1].name = name;
    sendText(res, 200, 'Battery name saved.');
  },

  'POST /chargeBattery': (req, res, params) => {
    const index = Number(params.get('index'));
    if (!Number.isInteger(index) || index < 1 || index > mockBatteries.length) {
      sendText(res, 400, 'Invalid battery index or relay selection failed.');
      return;
    }
    selectBattery(index);
    sendText(res, 200, `Selected charging battery: ${index}`);
  },

  'POST /chargeMode': (req, res, params) => {
    const mode = params.get('mode');
    if (mode !== 'auto' && mode !== 'manual') {
      sendText(res, 400, 'Mode must be auto or manual.');
      return;
    }
    chargingMode = mode;
    lastRotationAt = Date.now();
    sendText(res, 200, mode === 'auto' ? 'Automatic charging mode enabled.' : 'Manual charging mode enabled.');
  },

  'POST /chargerOverride': (req, res, params) => {
    const off = params.get('off');
    if (off !== 'true' && off !== 'false') {
      sendText(res, 400, "Parameter 'off' must be true or false.");
      return;
    }
    chargerOverrideOff = off === 'true';
    sendText(res, 200, chargerOverrideOff ? 'Charger override enabled (forced off).' : 'Charger override cleared.');
  },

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
