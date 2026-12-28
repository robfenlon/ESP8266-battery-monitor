import SettingsIcon from '@mui/icons-material/Settings';
import Alert from '@mui/material/Alert';
import Box from '@mui/material/Box';
import Button from '@mui/material/Button';
import Container from '@mui/material/Container';
import IconButton from '@mui/material/IconButton';
import Skeleton from '@mui/material/Skeleton';
import Stack from '@mui/material/Stack';
import Tooltip from '@mui/material/Tooltip';
import Typography from '@mui/material/Typography';
import { useState } from 'react';
import {
  errorMessage,
  renameBattery,
  selectChargingBattery,
  setChargerOverrideOff,
  setChargingMode,
  type ChargingMode,
} from './api';
import { batteryName, nextBatteryIndex } from './battery';
import { BatteryCard } from './components/BatteryCard';
import { ChargerPanel } from './components/ChargerPanel';
import { MaintenanceDrawer } from './components/MaintenanceDrawer';
import { VoltageHistory } from './components/VoltageHistory';
import { useFeedback } from './feedback';
import { useDeviceData } from './useDeviceData';

export const App = () => {
  const { data, updatedAt, failed, refresh } = useDeviceData();
  const { confirm, notify } = useFeedback();
  const [maintenanceOpen, setMaintenanceOpen] = useState(false);
  /** The relay command in progress: mode/override change, or a 1-based battery index. */
  const [pending, setPending] = useState<'mode' | 'override' | number | null>(null);

  const controlsDisabled = failed || !data?.relayReady || pending !== null;
  const renameDisabled = failed || pending !== null;

  const runCommand = async (
    target: 'mode' | 'override' | number,
    command: () => Promise<unknown>,
    successText: string,
    failureText: string,
  ) => {
    setPending(target);
    let succeeded = false;
    try {
      await command();
      notify('success', successText);
      succeeded = true;
    } catch (error) {
      notify('error', `${failureText}: ${errorMessage(error)}`);
    }
    await refresh();
    setPending(null);
    return succeeded;
  };

  const handleModeChange = async (mode: ChargingMode) => {
    await runCommand(
      'mode',
      () => setChargingMode(mode),
      mode === 'auto' ? 'Automatic mode enabled' : 'Manual mode enabled',
      'Mode change failed',
    );
  };

  const handleOverrideChange = async (overrideOff: boolean) => {
    await runCommand(
      'override',
      () => setChargerOverrideOff(overrideOff),
      overrideOff ? 'Charger forced off' : 'Charger override cleared',
      'Override update failed',
    );
  };

  const handleRename = async (index: number, name: string) =>
    runCommand(index, () => renameBattery(index, name), `Renamed to "${name}"`, 'Battery rename failed');

  const handleBatterySelect = async (index: number, name: string) => {
    const coolingDown = (data?.chargerCooldownRemainingMs ?? 0) > 0;
    const confirmed = await confirm({
      title: `Switch to ${name}?`,
      message: coolingDown
        ? 'The charger is already cooling down. Switching batteries will not restart the cooldown.'
        : data?.chargingBatteryIndex === 0
          ? 'No battery is selected yet, so there is no cooldown.'
          : 'The charger turns off for a 30-second cooldown, then resumes automatically.',
      confirmText: 'Switch battery',
    });
    if (!confirmed) return;
    await runCommand(
      index,
      () => selectChargingBattery(index),
      `${name} is now selected`,
      'Battery selection failed',
    );
  };

  return (
    <Container maxWidth="md" sx={{ py: { xs: 2, sm: 4 } }}>
      <Stack spacing={3}>
        <Stack component="header" direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between' }}>
          <Box>
            <Typography variant="h5" component="h1" sx={{ fontWeight: 700 }}>
              Laurel Battery Status
            </Typography>
            <Typography variant="body2" sx={{ color: 'text.secondary' }}>
              {updatedAt ? `Updated ${updatedAt.toLocaleTimeString()}` : failed ? 'Not connected' : 'Connecting…'}
            </Typography>
          </Box>
          <Tooltip title="Maintenance">
            <IconButton aria-label="Maintenance" onClick={() => setMaintenanceOpen(true)}>
              <SettingsIcon />
            </IconButton>
          </Tooltip>
        </Stack>

        {failed && (
          <Alert
            severity="error"
            action={
              <Button color="inherit" size="small" onClick={refresh}>
                Retry
              </Button>
            }
          >
            Unable to reach the device.{data && ' Voltages below are the last known values.'}
          </Alert>
        )}
        {!failed && data && !data.relayReady && (
          <Alert severity="warning">Relay outputs are unavailable, so charging controls are disabled.</Alert>
        )}
        {!failed && data?.chargerOverrideOff && (
          <Alert
            severity="warning"
            action={
              <Button color="inherit" size="small" onClick={() => setMaintenanceOpen(true)}>
                Maintenance
              </Button>
            }
          >
            Charger off override is active. Charging will remain off until cleared.
          </Alert>
        )}

        {data && (
          <>
            <ChargerPanel
              data={data}
              statusKnown={!failed}
              disabled={controlsDisabled}
              onModeChange={handleModeChange}
            />
            <Box
              component="section"
              aria-label="Batteries"
              sx={{
                display: 'grid',
                gap: 2,
                gridTemplateColumns: 'repeat(auto-fill, minmax(min(100%, 250px), 1fr))',
                opacity: failed ? 0.55 : 1,
              }}
            >
              {data.voltages.map((voltage, position) => {
                const index = position + 1;
                const name = batteryName(data, position);
                const nextUp = data.chargingMode === 'auto' && nextBatteryIndex(data) === index;
                return (
                  <BatteryCard
                    key={index}
                    name={name}
                    voltage={voltage}
                    selected={data.chargingBatteryIndex === index}
                    charging={data.chargingBatteryIndex === index && data.chargerEnabled}
                    nextUp={nextUp}
                    disabled={controlsDisabled}
                    renameDisabled={renameDisabled}
                    loading={pending === index}
                    onSelect={() => handleBatterySelect(index, name)}
                    onRename={(newName) => handleRename(index, newName)}
                  />
                );
              })}
            </Box>
            <VoltageHistory
              batteryNames={data.voltages.map((_, position) => batteryName(data, position))}
              initialBatteryIndex={data.chargingBatteryIndex || 1}
            />
          </>
        )}
        {!data && !failed && (
          <>
            <Skeleton variant="rounded" height={120} />
            <Skeleton variant="rounded" height={320} />
          </>
        )}
      </Stack>

      <MaintenanceDrawer
        open={maintenanceOpen}
        onClose={() => setMaintenanceOpen(false)}
        chargerOverrideOff={data?.chargerOverrideOff ?? false}
        overrideDisabled={controlsDisabled}
        onOverrideChange={handleOverrideChange}
      />
    </Container>
  );
};
