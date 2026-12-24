import type { DeviceData } from './api';

export const batteryName = (data: DeviceData, index: number) =>
  data.batteryConfig[index] || `Battery ${index + 1}`;

export interface BatteryHealth {
  label: string;
  color: 'default' | 'success' | 'warning' | 'error';
}

export const batteryHealth = (voltage: number | null): BatteryHealth => {
  if (voltage === null) return { label: 'No reading', color: 'error' };
  if (voltage < 2.0) return { label: 'Disconnected', color: 'default' };
  if (voltage < 12.0) return { label: 'Low', color: 'warning' };
  if (voltage > 15.0) return { label: 'High', color: 'error' };
  return { label: 'Good', color: 'success' };
};

const GAUGE_MIN_VOLTS = 10;
const GAUGE_MAX_VOLTS = 16;

/** Position of a voltage on the gauge, from 0 to 100. */
export const gaugePercent = (voltage: number | null) => {
  const fraction = ((voltage ?? 0) - GAUGE_MIN_VOLTS) / (GAUGE_MAX_VOLTS - GAUGE_MIN_VOLTS);
  return Math.min(1, Math.max(0, fraction)) * 100;
};

export const formatDuration = (milliseconds: number) => {
  const seconds = Math.floor(milliseconds / 1000);
  const minutes = Math.floor(seconds / 60);
  const hours = Math.floor(minutes / 60);
  const days = Math.floor(hours / 24);
  if (days > 0) return `${days} d ${hours % 24} h`;
  if (hours > 0) return `${hours} h ${minutes % 60} min`;
  if (minutes > 0) return `${minutes} min ${seconds % 60} s`;
  return `${seconds} s`;
};

/** The battery that automatic mode switches to next (1-based), if there is another connected one. */
export const nextBatteryIndex = (data: DeviceData) =>
  data.rotationOrder?.find((index) => index !== data.chargingBatteryIndex);
