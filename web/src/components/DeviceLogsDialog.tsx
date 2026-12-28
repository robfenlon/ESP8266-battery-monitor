import RefreshIcon from '@mui/icons-material/Refresh';
import Alert from '@mui/material/Alert';
import Box from '@mui/material/Box';
import Button from '@mui/material/Button';
import Dialog from '@mui/material/Dialog';
import DialogActions from '@mui/material/DialogActions';
import DialogContent from '@mui/material/DialogContent';
import DialogTitle from '@mui/material/DialogTitle';
import IconButton from '@mui/material/IconButton';
import Skeleton from '@mui/material/Skeleton';
import Stack from '@mui/material/Stack';
import Tooltip from '@mui/material/Tooltip';
import Typography from '@mui/material/Typography';
import { useEffect, useState } from 'react';
import { errorMessage, fetchDeviceLogs, type DeviceLogs } from '../api';

interface Props {
  open: boolean;
  onClose: () => void;
}

const formatUptime = (uptimeMs: number) => {
  const totalSeconds = Math.floor(uptimeMs / 1000);
  const hours = Math.floor(totalSeconds / 3600);
  const minutes = Math.floor((totalSeconds % 3600) / 60);
  const seconds = totalSeconds % 60;
  return `+${[hours, minutes, seconds].map((part) => String(part).padStart(2, '0')).join(':')}`;
};

const formatTimestamp = (timestamp: number | null, uptimeMs: number) =>
  timestamp === null
    ? formatUptime(uptimeMs)
    : new Date(timestamp * 1000).toLocaleString([], { month: 'short', day: 'numeric', hour: 'numeric', minute: '2-digit', second: '2-digit' });

export const DeviceLogsDialog = ({ open, onClose }: Props) => {
  const [data, setData] = useState<DeviceLogs | null>(null);
  const [loading, setLoading] = useState(false);
  const [refreshing, setRefreshing] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [refreshToken, setRefreshToken] = useState(0);

  useEffect(() => {
    if (!open) return undefined;

    let cancelled = false;
    let inFlight = false;
    const load = async (initial: boolean) => {
      if (inFlight) return;
      inFlight = true;
      if (initial) setLoading(true);
      else setRefreshing(true);
      try {
        const result = await fetchDeviceLogs();
        if (!cancelled) {
          setData(result);
          setError(null);
        }
      } catch (cause: unknown) {
        if (!cancelled) setError(errorMessage(cause));
      } finally {
        inFlight = false;
        if (!cancelled) {
          setLoading(false);
          setRefreshing(false);
        }
      }
    };

    void load(true);
    const intervalId = window.setInterval(() => void load(false), 15000);
    return () => {
      cancelled = true;
      window.clearInterval(intervalId);
    };
  }, [open, refreshToken]);

  const handleCopy = async () => {
    if (!data) return;
    const text = data.logs
      .map((entry) => `[${formatTimestamp(entry.timestamp, entry.uptimeMs)}] ${entry.message}`)
      .join('\n');
    try {
      await navigator.clipboard.writeText(text);
    } catch (cause: unknown) {
      setError(`Could not copy logs: ${errorMessage(cause)}`);
    }
  };

  return (
    <Dialog open={open} onClose={onClose} fullWidth maxWidth="md" aria-labelledby="device-logs-title">
      <DialogTitle id="device-logs-title" sx={{ pr: 7 }}>
        <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between' }}>
          <Box>
            <Typography component="span" variant="h6" sx={{ fontWeight: 700 }}>Device logs</Typography>
            <Typography component="div" variant="body2" color="text.secondary">
              Last 60 minutes · stored temporarily on the device
            </Typography>
          </Box>
          <Tooltip title="Refresh logs">
            <span>
              <IconButton aria-label="Refresh logs" disabled={loading || refreshing} onClick={() => setRefreshToken((value) => value + 1)}>
                <RefreshIcon />
              </IconButton>
            </span>
          </Tooltip>
        </Stack>
      </DialogTitle>
      <DialogContent dividers sx={{ minHeight: 260, maxHeight: { xs: '65vh', sm: '60vh' } }}>
        <Stack spacing={1.5}>
          {error && (
            <Alert
              severity="error"
              action={<Button color="inherit" size="small" onClick={() => setRefreshToken((value) => value + 1)}>Retry</Button>}
            >
              Could not load logs: {error}
            </Alert>
          )}
          {loading && !data ? (
            <Stack spacing={1}>
              <Skeleton variant="rounded" height={44} />
              <Skeleton variant="rounded" height={44} />
              <Skeleton variant="rounded" height={44} />
            </Stack>
          ) : data && data.logs.length > 0 ? (
            <Stack component="ol" spacing={0.75} sx={{ listStyle: 'none', m: 0, p: 0 }} aria-label="Recent device log messages">
              {data.logs.map((entry, index) => (
                <Box
                  component="li"
                  key={`${entry.uptimeMs}-${index}`}
                  sx={{
                    display: 'grid',
                    gridTemplateColumns: { xs: '1fr', sm: '150px minmax(0, 1fr)' },
                    gap: { xs: 0.25, sm: 1.5 },
                    px: 1.25,
                    py: 0.9,
                    borderRadius: 1.5,
                    bgcolor: index % 2 === 0 ? 'action.hover' : 'transparent',
                  }}
                >
                  <Typography
                    component="time"
                    variant="caption"
                    color="text.secondary"
                    sx={{ fontVariantNumeric: 'tabular-nums', whiteSpace: { sm: 'nowrap' } }}
                  >
                    {formatTimestamp(entry.timestamp, entry.uptimeMs)}
                  </Typography>
                  <Typography
                    component="code"
                    variant="body2"
                    sx={{ fontFamily: 'monospace', overflowWrap: 'anywhere', whiteSpace: 'pre-wrap' }}
                  >
                    {entry.message}
                  </Typography>
                </Box>
              ))}
            </Stack>
          ) : !error ? (
            <Box sx={{ minHeight: 210, display: 'grid', placeItems: 'center', textAlign: 'center', px: 2 }}>
              <Box>
                <Typography sx={{ fontWeight: 600 }}>No recent log messages</Typography>
                <Typography variant="body2" color="text.secondary" sx={{ mt: 0.5 }}>
                  New device messages will appear here. Logs are held in RAM and reset when the device restarts.
                </Typography>
              </Box>
            </Box>
          ) : null}
        </Stack>
      </DialogContent>
      <DialogActions sx={{ justifyContent: 'space-between', px: 3, py: 1.5 }}>
        <Typography variant="caption" color="text.secondary">
          {data ? `${data.logs.length} of ${data.maxEntries} lines · auto-refreshes every 15 seconds` : 'Auto-refreshes every 15 seconds'}
        </Typography>
        <Stack direction="row" spacing={1}>
          <Button color="inherit" onClick={onClose}>Close</Button>
          <Button variant="outlined" disabled={!data || data.logs.length === 0} onClick={() => void handleCopy()}>
            Copy logs
          </Button>
        </Stack>
      </DialogActions>
    </Dialog>
  );
};
