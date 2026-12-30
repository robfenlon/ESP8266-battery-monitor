export type ChargingMode = 'auto' | 'manual';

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
  /** True when the Maintenance "charger off" override is active. */
  chargerOverrideOff: boolean;
  /** Milliseconds until the charger may be turned on after a battery switch. */
  chargerCooldownRemainingMs: number;
  chargingMode: ChargingMode;
  /** Milliseconds until the next automatic battery switch (0 in manual mode). */
  nextRotationRemainingMs: number;
  /** 1-based battery indices in automatic rotation order, starting with the current battery. */
  rotationOrder: number[];
  relayReady: boolean;
}

export interface VoltageHistorySample {
  /** Unix epoch seconds. */
  timestamp: number;
  voltage: number;
  /** True when the charger relay was on for this battery at sample time; absent on older firmware. */
  activelyCharging?: boolean;
}

export interface VoltageHistory {
  batteryIndex: number;
  samples: VoltageHistorySample[];
}

export interface DeviceLogEntry {
  /** Milliseconds since the boot when this message was emitted; persisted entries may be from an earlier boot. */
  uptimeMs: number;
  /** Unix epoch seconds, or null if the device clock was not set. */
  timestamp: number | null;
  message: string;
}

export interface DeviceLogs {
  maxEntries: number;
  logs: DeviceLogEntry[];
  clockSet: boolean;
}

export interface HistoryStorageUsage {
  usedBytes: number;
  capacityBytes: number;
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

/** `since` (Unix epoch seconds) limits the response to samples recorded at or after that time. */
export const fetchVoltageHistory = async (
  index: number,
  since?: number,
  signal?: AbortSignal,
): Promise<VoltageHistory> => {
  const query = new URLSearchParams({ index: String(index) });
  if (since !== undefined) query.set('since', String(since));
  const response = await fetch(`/batteryVoltageHistory?${query}`, { signal });
  if (!response.ok) {
    throw new Error(`Failed to fetch voltage history: ${response.status} ${response.statusText}`);
  }
  return response.json();
};

export const fetchDeviceLogs = async (): Promise<DeviceLogs> => {
  const response = await fetch('/deviceLogs');
  if (!response.ok) {
    throw new Error(`Failed to fetch device logs: ${response.status} ${response.statusText}`);
  }
  return response.json();
};

export const fetchHistoryStorageUsage = async (): Promise<HistoryStorageUsage> => {
  const response = await fetch('/historyStorage');
  if (!response.ok) {
    throw new Error(`Failed to fetch battery-history storage usage: ${response.status} ${response.statusText}`);
  }
  return response.json();
};

const post = async (endpoint: string): Promise<string> => {
  const response = await fetch(endpoint, { method: 'POST' });
  const text = await response.text();
  if (!response.ok) throw new Error(text);
  return text;
};

export const setChargingMode = (mode: ChargingMode) => post(`/chargeMode?mode=${mode}`);

export const setChargerOverrideOff = (off: boolean) => post(`/chargerOverride?off=${off}`);

export const selectChargingBattery = (index: number) => post(`/chargeBattery?index=${index}`);

export const renameBattery = (index: number, name: string) =>
  post(`/batteryName?index=${index}&name=${encodeURIComponent(name)}`);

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
