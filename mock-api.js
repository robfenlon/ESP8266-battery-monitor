const http = require('http');

const port = 3000;

const batteryStates = {
  disconnected: { min: 0, max: 1.99 },
  low: { min: 2.0, max: 11.99 },
  good: { min: 12.0, max: 15.0 },
  high: { min: 15.01, max: 16.5 }
};

const randomBetween = (min, max) => Number((Math.random() * (max - min) + min).toFixed(2));

const mockBatteryConfig = ["Glanza", "Starlet", "R1200 GS", "MX-5"];

const generateMockVoltages = () => Array.from({ length: 4 }, () => {
  const states = Object.keys(batteryStates);
  const state = states[Math.floor(Math.random() * states.length)];
  const { min, max } = batteryStates[state];
  return randomBetween(min, max);
});

const getMockApplicationJson = () => ({
  voltages: generateMockVoltages(),
  batteryConfig: mockBatteryConfig,
  chargingBatteryIndex: Math.floor(Math.random() * 4) + 1,
  lastSwitchTimestamp: Date.now() - Math.floor(Math.random() * 60000000)
});

const server = http.createServer((req, res) => {
  res.setHeader('Content-Type', 'application/json');
  res.setHeader('Access-Control-Allow-Origin', '*');
  res.setHeader('Access-Control-Allow-Methods', 'GET, POST, OPTIONS');
  res.setHeader('Access-Control-Allow-Headers', 'Content-Type');

  if (req.method === 'OPTIONS') {
    res.statusCode = 204;
    res.end();
    return;
  }



  if (req.url === '/data') {
    res.statusCode = 200;
    res.end(JSON.stringify(getMockApplicationJson()));
    return;
  }

  if (req.url === '/chargeBattery') {
    res.statusCode = 200;
    res.end((Math.floor(Math.random() * 4) + 1).toString());
    return;
  }

  if (req.url === '/batteryVoltages') {
    res.statusCode = 200;
    res.end(JSON.stringify(generateMockVoltages()));
    return;
  }

  if (req.method === 'POST' && req.url === '/formatSD') {
    res.statusCode = 200;
    res.setHeader('Content-Type', 'text/plain');
    res.end('Mock SD card format successful.');
    return;
  }

  res.statusCode = 404;
  res.end(JSON.stringify({ error: 'Not found' }));
});

server.listen(port, () => {
  console.log(`Mock API listening on http://localhost:${port}`);
});
