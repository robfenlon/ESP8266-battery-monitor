import { useCallback, useEffect, useState } from 'react';
import { fetchDeviceData, type DeviceData } from './api';

const POLL_INTERVAL_MS = 10_000;

export const useDeviceData = () => {
  /** Last successful response; kept after a failed poll. */
  const [data, setData] = useState<DeviceData | null>(null);
  /** When `data` was received. */
  const [updatedAt, setUpdatedAt] = useState<Date | null>(null);
  /** Whether the most recent poll failed. */
  const [failed, setFailed] = useState(false);

  const refresh = useCallback(async () => {
    try {
      setData(await fetchDeviceData());
      setUpdatedAt(new Date());
      setFailed(false);
    } catch (error) {
      console.error(error);
      setFailed(true);
    }
  }, []);

  useEffect(() => {
    void refresh();
    const timer = setInterval(refresh, POLL_INTERVAL_MS);
    return () => clearInterval(timer);
  }, [refresh]);

  return { data, updatedAt, failed, refresh };
};
