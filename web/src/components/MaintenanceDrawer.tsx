import CloseIcon from '@mui/icons-material/Close';
import Box from '@mui/material/Box';
import Button from '@mui/material/Button';
import Divider from '@mui/material/Divider';
import Drawer from '@mui/material/Drawer';
import FormControlLabel from '@mui/material/FormControlLabel';
import IconButton from '@mui/material/IconButton';
import LinearProgress from '@mui/material/LinearProgress';
import Stack from '@mui/material/Stack';
import Switch from '@mui/material/Switch';
import Typography from '@mui/material/Typography';
import { useEffect, useState } from 'react';
import { errorMessage, fetchHistoryStorageUsage, type HistoryStorageUsage } from '../api';
import { DeviceLogsDialog } from './DeviceLogsDialog';
import { FirmwareUpload } from './FirmwareUpload';

interface Props {
  open: boolean;
  onClose: () => void;
  chargerOverrideOff: boolean;
  overrideDisabled: boolean;
  onOverrideChange: (overrideOff: boolean) => void;
}

// keepMounted preserves upload progress when the drawer is closed and reopened.
export const MaintenanceDrawer = ({
  open,
  onClose,
  chargerOverrideOff,
  overrideDisabled,
  onOverrideChange,
}: Props) => {
  const [logsOpen, setLogsOpen] = useState(false);
  const [historyUsage, setHistoryUsage] = useState<HistoryStorageUsage | null>(null);
  const [historyUsageError, setHistoryUsageError] = useState<string | null>(null);

  useEffect(() => {
    if (!open) return undefined;
    let cancelled = false;
    const load = async () => {
      try {
        const usage = await fetchHistoryStorageUsage();
        if (!cancelled) {
          setHistoryUsage(usage);
          setHistoryUsageError(null);
        }
      } catch (cause: unknown) {
        if (!cancelled) setHistoryUsageError(errorMessage(cause));
      }
    };
    void load();
    const intervalId = window.setInterval(() => void load(), 30000);
    return () => {
      cancelled = true;
      window.clearInterval(intervalId);
    };
  }, [open]);

  const formatKib = (bytes: number) => `${(bytes / 1024).toFixed(1)} KiB`;

  return (
    <>
      <Drawer anchor="right" open={open} onClose={onClose} keepMounted aria-labelledby="maintenance-title">
        <Box sx={{ width: { xs: '100vw', sm: 400 }, p: 3 }}>
          <Stack spacing={3}>
            <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between' }}>
              <Typography id="maintenance-title" variant="h6" component="h2">
                Maintenance
              </Typography>
              <IconButton aria-label="Close" edge="end" onClick={onClose}>
                <CloseIcon />
              </IconButton>
            </Stack>

            <Stack component="section" spacing={1}>
              <Typography variant="subtitle1" component="h3" sx={{ fontWeight: 600 }}>
                Charger override
              </Typography>
              <Typography variant="body2" sx={{ color: 'text.secondary' }}>
                Forces the charger relay off regardless of mode or selected battery. Persists across reboots.
              </Typography>
              <FormControlLabel
                label="Keep charger off"
                control={
                  <Switch
                    color="warning"
                    checked={chargerOverrideOff}
                    disabled={overrideDisabled}
                    onChange={(event) => onOverrideChange(event.target.checked)}
                  />
                }
              />
            </Stack>

            <Divider />
            <Stack component="section" spacing={1}>
              <Typography variant="subtitle1" component="h3" sx={{ fontWeight: 600 }}>
                Battery history storage
              </Typography>
              {historyUsage ? (
                <>
                  <Typography variant="body2" color="text.secondary">
                    {formatKib(historyUsage.usedBytes)} of {formatKib(historyUsage.capacityBytes)} used
                  </Typography>
                  <LinearProgress
                    variant="determinate"
                    value={historyUsage.capacityBytes > 0 ? Math.min(100, (historyUsage.usedBytes / historyUsage.capacityBytes) * 100) : 0}
                    aria-label="Battery history storage used"
                  />
                </>
              ) : (
                <Typography variant="body2" color={historyUsageError ? 'error' : 'text.secondary'}>
                  {historyUsageError ? `Storage usage unavailable: ${historyUsageError}` : 'Loading storage usage…'}
                </Typography>
              )}
              <Typography variant="caption" color="text.secondary">
                Oldest history is overwritten when the 750 KiB retention capacity is reached.
              </Typography>
            </Stack>

            <Divider />
            <Stack component="section" spacing={1}>
              <Typography variant="subtitle1" component="h3" sx={{ fontWeight: 600 }}>
                Diagnostics
              </Typography>
              <Typography variant="body2" sx={{ color: 'text.secondary' }}>
                Review recent device messages to help diagnose connection or sensor issues.
              </Typography>
              <Button variant="outlined" onClick={() => setLogsOpen(true)}>
                View device logs
              </Button>
            </Stack>

            <Divider />
            <FirmwareUpload />
          </Stack>
        </Box>
      </Drawer>
      <DeviceLogsDialog open={logsOpen} onClose={() => setLogsOpen(false)} />
    </>
  );
};
