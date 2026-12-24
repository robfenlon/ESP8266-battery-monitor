import ArrowForwardIcon from '@mui/icons-material/ArrowForward';
import BoltIcon from '@mui/icons-material/Bolt';
import HourglassTopIcon from '@mui/icons-material/HourglassTop';
import PowerOffIcon from '@mui/icons-material/PowerOff';
import Avatar from '@mui/material/Avatar';
import Box from '@mui/material/Box';
import Card from '@mui/material/Card';
import Chip from '@mui/material/Chip';
import Divider from '@mui/material/Divider';
import Stack from '@mui/material/Stack';
import ToggleButton from '@mui/material/ToggleButton';
import ToggleButtonGroup from '@mui/material/ToggleButtonGroup';
import Typography from '@mui/material/Typography';
import { Fragment, useEffect, useState } from 'react';
import type { ChargingMode, DeviceData } from '../api';
import { batteryName, formatDuration, nextBatteryIndex } from '../battery';

interface Props {
  data: DeviceData;
  /** False when the device is unreachable, so `data` may be out of date. */
  statusKnown: boolean;
  disabled: boolean;
  onModeChange: (mode: ChargingMode) => void;
}

const describe = (data: DeviceData, statusKnown: boolean, cooldownSeconds: number) => {
  if (!statusKnown) {
    return { title: 'Charger status unknown', detail: 'The charger may still be on.' };
  }
  if (data.chargerOverrideOff) {
    return {
      title: 'Charger override: OFF',
      detail: 'Disabled in Maintenance. Turn off the override to resume charging.',
    };
  }
  if (data.chargingBatteryIndex === 0) {
    return {
      title: 'No battery selected',
      detail:
        data.chargingMode === 'auto'
          ? 'Charging starts when a battery is connected.'
          : 'Choose a battery below or enable Automatic mode.',
    };
  }
  const name = batteryName(data, data.chargingBatteryIndex - 1);
  if (cooldownSeconds > 0) {
    return {
      title: 'Charger cooling down',
      detail: `${name} is selected. Charging starts in ${cooldownSeconds} s.`,
    };
  }
  return data.chargerEnabled
    ? { title: `Charging ${name}`, detail: 'Charger mains supply is on.' }
    : { title: 'Charger is off', detail: `${name} is selected.` };
};

export const ChargerPanel = ({ data, statusKnown, disabled, onModeChange }: Props) => {
  const [cooldownSeconds, setCooldownSeconds] = useState(0);
  const [nextRotationMs, setNextRotationMs] = useState(0);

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

  useEffect(() => {
    const remainingMs = statusKnown && data.chargingMode === 'auto' ? data.nextRotationRemainingMs ?? 0 : 0;
    if (remainingMs <= 0) {
      setNextRotationMs(0);
      return;
    }

    const endsAt = Date.now() + remainingMs;
    const tick = () => setNextRotationMs(Math.max(0, endsAt - Date.now()));
    tick();
    const timer = setInterval(tick, 1000);
    return () => clearInterval(timer);
  }, [data, statusKnown]);

  const { title, detail } = describe(data, statusKnown, cooldownSeconds);
  const active = statusKnown && data.chargerEnabled;
  const coolingDown = statusKnown && cooldownSeconds > 0;
  const autoMode = data.chargingMode === 'auto';
  const rotationOrder = data.rotationOrder ?? [];
  const currentConnected = rotationOrder.includes(data.chargingBatteryIndex);
  const hasNext = nextBatteryIndex(data) !== undefined;

  return (
    <Card component="section" aria-label="Charger" variant="outlined" sx={{ p: { xs: 2, sm: 3 } }}>
      <Stack spacing={2}>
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

          <ToggleButtonGroup
            exclusive
            size="small"
            color="primary"
            value={data.chargingMode}
            disabled={disabled}
            aria-label="Charging mode"
            onChange={(_, value: ChargingMode | null) => {
              if (value && value !== data.chargingMode) onModeChange(value);
            }}
          >
            <ToggleButton value="manual">Manual</ToggleButton>
            <ToggleButton value="auto">Automatic</ToggleButton>
          </ToggleButtonGroup>
        </Stack>

        {autoMode && (
          <>
            <Divider />
            <Stack spacing={1}>
              <Stack
                direction={{ xs: 'column', sm: 'row' }}
                spacing={0.5}
                sx={{ justifyContent: 'space-between', alignItems: { sm: 'center' } }}
              >
                <Typography variant="body2" sx={{ fontWeight: 600 }}>
                  Automatic cycle (every 12 hours)
                </Typography>
                <Typography variant="body2" sx={{ color: 'text.secondary' }}>
                  {!hasNext
                    ? currentConnected
                      ? 'Only 1 connected battery'
                      : 'No connected batteries above 6 V'
                    : currentConnected
                      ? `Next switch in ${formatDuration(nextRotationMs)}`
                      : 'Switching to a connected battery…'}
                </Typography>
              </Stack>

              {rotationOrder.length > 0 && (
                <Stack direction="row" spacing={0.75} useFlexGap sx={{ flexWrap: 'wrap', alignItems: 'center' }}>
                  {rotationOrder.map((batteryIndex, step) => {
                    const isCurrent = batteryIndex === data.chargingBatteryIndex;
                    return (
                      <Fragment key={batteryIndex}>
                        {step > 0 && <ArrowForwardIcon fontSize="small" sx={{ color: 'text.secondary' }} />}
                        <Chip
                          size="small"
                          color={isCurrent ? 'primary' : 'default'}
                          variant={isCurrent ? 'filled' : 'outlined'}
                          icon={isCurrent && active ? <BoltIcon /> : undefined}
                          label={batteryName(data, batteryIndex - 1)}
                        />
                      </Fragment>
                    );
                  })}
                </Stack>
              )}
            </Stack>
          </>
        )}
      </Stack>
    </Card>
  );
};
