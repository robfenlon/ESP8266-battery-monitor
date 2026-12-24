/** Response of GET /data. See WebServer::getApplicationJson in the firmware. */
export interface DeviceData {
  /** One entry per battery; null when there is no valid reading. */
  voltages: (number | null)[];
  batteryConfig: string[];
  /** 1-based; 0 when no battery is selected. */
  chargingBatteryIndex: number;
  /** Milliseconds since device boot; 0 when no switch has happened. */
  lastSwitchTimestamp: number;
  chargerEnabled: boolean;
  /** Milliseconds until the charger may be turned on after a battery switch. */
  chargerCooldownRemainingMs: number;
  relayReady: boolean;
}

export const errorMessage = (error: unknown) =>
  error instanceof Error ? error.message : String(error);

export const fetchDeviceData = async (): Promise<DeviceData> => {
  const response = await fetch('/data');
  if (!response.ok) {
    throw new Error(`Failed to fetch application data: ${response.status} ${response.statusText}`);
  }
  return response.json();
};

const post = async (endpoint: string): Promise<string> => {
  const response = await fetch(endpoint, { method: 'POST' });
  const text = await response.text();
  if (!response.ok) throw new Error(text);
  return text;
};

export const setCharger = (enabled: boolean) => post(`/charger?state=${enabled ? 'on' : 'off'}`);

export const selectChargingBattery = (index: number) => post(`/chargeBattery?index=${index}`);

export const formatSdCard = () => post('/formatSD');

const sleep = (ms: number) => new Promise((resolve) => setTimeout(resolve, ms));

/** Resolves when the device answers again after a firmware update. */
export const waitForRestart = async () => {
  await sleep(5000); // The device keeps answering for a moment before it restarts.
  for (;;) {
    try {
      const response = await fetch('/data', { signal: AbortSignal.timeout(3000) });
      if (response.ok) return;
    } catch {
      // Still restarting.
    }
    await sleep(1000);
  }
};

/** Uses XMLHttpRequest because fetch does not report upload progress. */
export const uploadFirmware = (file: File, onProgress: (percent: number) => void): Promise<string> =>
  new Promise((resolve, reject) => {
    const formData = new FormData();
    formData.append('firmware', file, file.name);

    const request = new XMLHttpRequest();
    request.open('POST', '/update');
    request.upload.addEventListener('progress', (event) => {
      if (event.lengthComputable) onProgress(Math.round((event.loaded / event.total) * 100));
    });
    request.addEventListener('load', () => {
      if (request.status >= 200 && request.status < 300) {
        resolve(request.responseText);
      } else {
        reject(new Error(`Upload failed (${request.status}): ${request.responseText || request.statusText}`));
      }
    });
    request.addEventListener('error', () => {
      reject(new Error('Upload failed. Check the connection and try again.'));
    });
    request.send(formData);
  });
