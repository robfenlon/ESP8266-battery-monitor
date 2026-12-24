import BoltIcon from '@mui/icons-material/Bolt';
import HourglassTopIcon from '@mui/icons-material/HourglassTop';
import PowerOffIcon from '@mui/icons-material/PowerOff';
import Avatar from '@mui/material/Avatar';
import Box from '@mui/material/Box';
import Card from '@mui/material/Card';
import FormControlLabel from '@mui/material/FormControlLabel';
import Stack from '@mui/material/Stack';
import Switch from '@mui/material/Switch';
import Typography from '@mui/material/Typography';
import { useEffect, useState } from 'react';
import type { DeviceData } from '../api';
import { batteryName, formatDuration } from '../battery';

interface Props {
  data: DeviceData;
  /** False when the device is unreachable, so `data` may be out of date. */
  statusKnown: boolean;
  disabled: boolean;
  onChange: (enabled: boolean) => void;
}

const describe = (data: DeviceData, statusKnown: boolean, cooldownSeconds: number) => {
  if (!statusKnown) {
    return { title: 'Charger status unknown', detail: 'The charger may still be on.' };
  }
  if (data.chargingBatteryIndex === 0) {
    return { title: 'No battery selected', detail: 'Choose a battery below to start charging.' };
  }
  const name = batteryName(data, data.chargingBatteryIndex - 1);
  if (cooldownSeconds > 0) {
    return {
      title: 'Charger cooling down',
      detail: `${name} is selected. Ready to charge in ${cooldownSeconds} s.`,
    };
  }
  return data.chargerEnabled
    ? { title: `Charging ${name}`, detail: 'Charger mains supply is on.' }
    : { title: 'Charger is off', detail: `${name} is selected and ready to charge.` };
};

export const ChargerPanel = ({ data, statusKnown, disabled, onChange }: Props) => {
  const [cooldownSeconds, setCooldownSeconds] = useState(0);

  useEffect(() => {
    const remainingMs = statusKnown ? data.chargerCooldownRemainingMs ?? 0 : 0;
    if (remainingMs <= 0) {
      setCooldownSeconds(0);
      return;
    }

    const endsAt = Date.now() + remainingMs;
    const tick = () => setCooldownSeconds(Math.max(0, Math.ceil((endsAt - Date.now()) / 1000)));
    tick();
    const timer = setInterval(tick, 1000);
    return () => clearInterval(timer);
  }, [data, statusKnown]);

  const { title, detail } = describe(data, statusKnown, cooldownSeconds);
  const active = statusKnown && data.chargerEnabled;
  const coolingDown = statusKnown && cooldownSeconds > 0;
  // The device refuses to turn on without a battery or during cooldown. Turning off is always allowed.
  const cannotTurnOn = !data.chargerEnabled && (data.chargingBatteryIndex === 0 || coolingDown);

  return (
    <Card component="section" aria-label="Charger" variant="outlined" sx={{ p: { xs: 2, sm: 3 } }}>
      <Stack
        direction={{ xs: 'column', sm: 'row' }}
        spacing={2}
        sx={{ alignItems: { sm: 'center' }, justifyContent: 'space-between' }}
      >
        <Stack direction="row" spacing={2} sx={{ alignItems: 'center' }}>
          <Avatar
            sx={{
              width: 56,
              height: 56,
              bgcolor: active ? 'warning.main' : 'action.disabledBackground',
              color: active ? 'warning.contrastText' : 'text.secondary',
            }}
          >
            {active ? <BoltIcon fontSize="large" /> : coolingDown ? <HourglassTopIcon /> : <PowerOffIcon />}
          </Avatar>
          <Box role="status">
            <Typography variant="h6" component="h2">
              {title}
            </Typography>
            <Typography variant="body2" sx={{ color: 'text.secondary' }}>
              {detail}
            </Typography>
            <Typography variant="caption" sx={{ color: 'text.secondary' }}>
              {data.lastSwitchTimestamp >= 1000
                ? `Last battery switch: ${formatDuration(data.lastSwitchTimestamp)} after device boot`
                : 'No battery switch recorded'}
            </Typography>
          </Box>
        </Stack>
        <FormControlLabel
          sx={{ m: 0, flexShrink: 0 }}
          labelPlacement="start"
          label="Charger supply"
          control={
            <Switch
              color="warning"
              checked={data.chargerEnabled}
              disabled={disabled || cannotTurnOn}
              onChange={(event) => onChange(event.target.checked)}
            />
          }
        />
      </Stack>
    </Card>
  );
};
