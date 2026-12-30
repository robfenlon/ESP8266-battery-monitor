import AccessTimeIcon from '@mui/icons-material/AccessTime';
import Alert from '@mui/material/Alert';
import Box from '@mui/material/Box';
import Button from '@mui/material/Button';
import Card from '@mui/material/Card';
import FormControl from '@mui/material/FormControl';
import InputLabel from '@mui/material/InputLabel';
import MenuItem from '@mui/material/MenuItem';
import Select from '@mui/material/Select';
import Skeleton from '@mui/material/Skeleton';
import Stack from '@mui/material/Stack';
import ToggleButton from '@mui/material/ToggleButton';
import ToggleButtonGroup from '@mui/material/ToggleButtonGroup';
import Typography from '@mui/material/Typography';
import { useEffect, useMemo, useRef, useState } from 'react';
import { errorMessage, fetchVoltageHistory, type VoltageHistorySample } from '../api';

const ranges = [
  { label: '24 hours', value: 'day', durationMs: 24 * 60 * 60 * 1000 },
  { label: '7 days', value: 'week', durationMs: 7 * 24 * 60 * 60 * 1000 },
  { label: '30 days', value: 'month', durationMs: 30 * 24 * 60 * 60 * 1000 },
  { label: 'All', value: 'all', durationMs: null },
] as const;

type Range = (typeof ranges)[number]['value'];

interface Props {
  batteryNames: string[];
  initialBatteryIndex: number;
}

const formatVoltage = (value: number) => `${value.toFixed(2)} V`;
const formatDateTime = (timestamp: number) =>
  new Date(timestamp * 1000).toLocaleString([], { dateStyle: 'medium', timeStyle: 'short' });

const VoltageChart = ({ samples, range }: { samples: VoltageHistorySample[]; range: Range }) => {
  const width = 800;
  const height = 280;
  const margin = { top: 18, right: 18, bottom: 42, left: 58 };
  const chartWidth = width - margin.left - margin.right;
  const chartHeight = height - margin.top - margin.bottom;
  const nowSeconds = Date.now() / 1000;
  const activeRange = ranges.find((item) => item.value === range)!;
  const filtered = activeRange.durationMs === null
    ? samples
    : samples.filter((sample) => sample.timestamp >= nowSeconds - activeRange.durationMs / 1000);

  if (filtered.length === 0) return null;

  const minValue = Math.min(...filtered.map((sample) => sample.voltage));
  const maxValue = Math.max(...filtered.map((sample) => sample.voltage));
  const valuePadding = Math.max((maxValue - minValue) * 0.15, 0.15);
  const yMin = Math.floor((minValue - valuePadding) * 2) / 2;
  const yMax = Math.ceil((maxValue + valuePadding) * 2) / 2;
  const firstTime = filtered[0].timestamp;
  const lastTime = filtered[filtered.length - 1].timestamp;
  const xMin = activeRange.durationMs === null
    ? (firstTime === lastTime ? firstTime - 1800 : firstTime)
    : nowSeconds - activeRange.durationMs / 1000;
  const xMax = activeRange.durationMs === null
    ? (firstTime === lastTime ? lastTime + 1800 : lastTime)
    : nowSeconds;
  const x = (timestamp: number) => margin.left + ((timestamp - xMin) / (xMax - xMin)) * chartWidth;
  const y = (voltage: number) => margin.top + ((yMax - voltage) / (yMax - yMin)) * chartHeight;
  const yTicks = Array.from({ length: 5 }, (_, index) => yMin + ((yMax - yMin) * index) / 4);
  const xTicks = Array.from({ length: 5 }, (_, index) => xMin + ((xMax - xMin) * index) / 4);
  const maxGapSeconds = 45 * 60;
  const stride = Math.max(1, Math.ceil(filtered.length / 350));
  const selectedIndices = new Set<number>();
  for (let index = 0; index < filtered.length; index += stride) selectedIndices.add(index);
  selectedIndices.add(filtered.length - 1);
  for (let index = 1; index < filtered.length; index += 1) {
    const changedState = (filtered[index - 1].activelyCharging === true) !==
      (filtered[index].activelyCharging === true);
    const gap = filtered[index].timestamp - filtered[index - 1].timestamp > maxGapSeconds;
    if (changedState || gap) {
      selectedIndices.add(index - 1);
      selectedIndices.add(index);
    }
  }
  const chartSamples = [...selectedIndices].sort((a, b) => a - b).map((index) => filtered[index]);
  const paths: { d: string; color: string }[] = [];
  let path = '';
  let pathColor = '';
  const primaryColor = 'var(--mui-palette-primary-main)';
  const chargingColor = 'var(--mui-palette-success-main)';
  const flushPath = () => {
    if (path) paths.push({ d: path, color: pathColor });
    path = '';
  };
  let previous: VoltageHistorySample | undefined;
  for (const sample of chartSamples) {
    const point = `${x(sample.timestamp).toFixed(1)} ${y(sample.voltage).toFixed(1)}`;
    const sampleColor = sample.activelyCharging === true ? chargingColor : primaryColor;
    if (!previous || sample.timestamp - previous.timestamp > maxGapSeconds) {
      flushPath();
      pathColor = sampleColor;
      path = `M ${point} `;
      previous = sample;
      continue;
    }

    const edgeColor = previous.activelyCharging === true && sample.activelyCharging === true
      ? chargingColor
      : primaryColor;
    if (edgeColor !== pathColor) {
      flushPath();
      pathColor = edgeColor;
      path = `M ${x(previous.timestamp).toFixed(1)} ${y(previous.voltage).toFixed(1)} `;
    }
    path += `L ${point} `;
    previous = sample;
  }
  flushPath();
  const markerSamples = filtered.length <= 80
    ? chartSamples
    : chartSamples.filter((sample) => sample.activelyCharging === true);

  const timeLabel = (timestamp: number) => {
    const date = new Date(timestamp * 1000);
    const options: Intl.DateTimeFormatOptions =
      xMax - xMin > 2 * 24 * 60 * 60 ? { month: 'short', day: 'numeric' } : { hour: 'numeric', minute: '2-digit' };
    return date.toLocaleString([], options);
  };

  return (
    <Box sx={{ width: '100%', overflow: 'hidden' }}>
      <Stack direction="row" spacing={2} sx={{ alignItems: 'center', mb: 0.5 }}>
        {[
          { label: 'Not actively charging', color: 'var(--mui-palette-primary-main)' },
          { label: 'Charger relay active', color: 'var(--mui-palette-success-main)' },
        ].map((item) => (
          <Stack key={item.label} direction="row" spacing={0.75} sx={{ alignItems: 'center' }}>
            <Box aria-hidden="true" sx={{ width: 18, borderTop: `3px solid ${item.color}`, borderRadius: 2 }} />
            <Typography variant="caption" color="text.secondary">{item.label}</Typography>
          </Stack>
        ))}
      </Stack>
      <svg
        viewBox={`0 0 ${width} ${height}`}
        role="img"
        aria-label={`Battery voltage history from ${formatDateTime(filtered[0].timestamp)} to ${formatDateTime(filtered[filtered.length - 1].timestamp)}`}
        style={{ display: 'block', width: '100%', height: 'auto', overflow: 'visible' }}
      >
        {yTicks.map((tick) => (
          <g key={`y-${tick}`}>
            <line x1={margin.left} x2={width - margin.right} y1={y(tick)} y2={y(tick)} stroke="var(--mui-palette-divider)" strokeDasharray="3 5" />
            <text x={margin.left - 10} y={y(tick) + 4} textAnchor="end" fill="var(--mui-palette-text-secondary)" fontSize="12">
              {tick.toFixed(1)} V
            </text>
          </g>
        ))}
        {xTicks.map((tick) => (
          <g key={`x-${tick}`}>
            <line x1={x(tick)} x2={x(tick)} y1={margin.top} y2={height - margin.bottom} stroke="var(--mui-palette-divider)" strokeDasharray="3 5" />
            <text x={x(tick)} y={height - 13} textAnchor="middle" fill="var(--mui-palette-text-secondary)" fontSize="11">
              {timeLabel(tick)}
            </text>
          </g>
        ))}
        {paths.map((item, index) => (
          <path key={`history-segment-${index}`} d={item.d} fill="none" stroke={item.color} strokeWidth="2.5" strokeLinejoin="round" strokeLinecap="round" />
        ))}
        {markerSamples.map((sample, index) => (
          <circle key={`${sample.timestamp}-${index}`} cx={x(sample.timestamp)} cy={y(sample.voltage)} r="3.5" fill={sample.activelyCharging === true ? chargingColor : primaryColor} stroke="var(--mui-palette-background-paper)" strokeWidth="1.5">
            <title>{`${formatDateTime(sample.timestamp)} · ${formatVoltage(sample.voltage)}${sample.activelyCharging === true ? ' · Charger relay active' : ''}`}</title>
          </circle>
        ))}
      </svg>
    </Box>
  );
};

interface CachedHistory {
  /** Earliest timestamp requested from the device; null when the whole history was requested. */
  since: number | null;
  samples: VoltageHistorySample[];
}

export const VoltageHistory = ({ batteryNames, initialBatteryIndex }: Props) => {
  const [batteryIndex, setBatteryIndex] = useState(initialBatteryIndex);
  const [range, setRange] = useState<Range>('day');
  const [samples, setSamples] = useState<VoltageHistorySample[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<string | null>(null);
  const [retry, setRetry] = useState(0);
  const cache = useRef(new Map<number, CachedHistory>());
  const batteryName = batteryNames[batteryIndex - 1] ?? `Battery ${batteryIndex}`;

  useEffect(() => {
    const selectedRange = ranges.find((item) => item.value === range)!;
    const since = selectedRange.durationMs === null
      ? null
      : Math.floor((Date.now() - selectedRange.durationMs) / 1000);
    const cached = cache.current.get(batteryIndex);
    setError(null);
    if (cached && (cached.since === null || (since !== null && cached.since <= since))) {
      setSamples(cached.samples);
      setLoading(false);
      return;
    }

    // Aborting closes the connection, so the device stops streaming a response nobody needs.
    const controller = new AbortController();
    setSamples(cached?.samples ?? []);
    setLoading(true);
    void fetchVoltageHistory(batteryIndex, since ?? undefined, controller.signal)
      .then((history) => {
        if (controller.signal.aborted) return;
        const ordered = [...history.samples].sort((a, b) => a.timestamp - b.timestamp);
        cache.current.set(batteryIndex, { since, samples: ordered });
        setSamples(ordered);
        setLoading(false);
      })
      .catch((cause: unknown) => {
        if (controller.signal.aborted) return;
        setError(errorMessage(cause));
        setLoading(false);
      });

    return () => controller.abort();
  }, [batteryIndex, range, retry]);

  const filteredCount = useMemo(() => {
    const selectedRange = ranges.find((item) => item.value === range)!;
    if (selectedRange.durationMs === null) return samples.length;
    const threshold = Date.now() / 1000 - selectedRange.durationMs / 1000;
    return samples.filter((sample) => sample.timestamp >= threshold).length;
  }, [range, samples]);
  const latest = samples[samples.length - 1];

  return (
    <Card component="section" variant="outlined" aria-labelledby="voltage-history-title" sx={{ p: { xs: 2, sm: 2.5 } }}>
      <Stack spacing={2}>
        <Stack
          direction={{ xs: 'column', sm: 'row' }}
          spacing={1.5}
          sx={{ alignItems: { xs: 'stretch', sm: 'center' }, justifyContent: 'space-between' }}
        >
          <Box>
            <Typography id="voltage-history-title" component="h2" variant="h6" sx={{ fontWeight: 700 }}>
              Voltage history
            </Typography>
            <Typography variant="body2" color="text.secondary">
              {latest ? `Latest: ${formatVoltage(latest.voltage)} · ${formatDateTime(latest.timestamp)}` : 'Recorded approximately every 15 minutes'}
            </Typography>
          </Box>
          <FormControl size="small" sx={{ minWidth: { xs: '100%', sm: 190 } }}>
            <InputLabel id="history-battery-label">Battery</InputLabel>
            <Select
              labelId="history-battery-label"
              value={batteryIndex}
              label="Battery"
              onChange={(event) => setBatteryIndex(Number(event.target.value))}
            >
              {batteryNames.map((name, position) => (
                <MenuItem key={position + 1} value={position + 1}>{name}</MenuItem>
              ))}
            </Select>
          </FormControl>
        </Stack>

        <Stack direction={{ xs: 'column', sm: 'row' }} spacing={1.5} sx={{ alignItems: { xs: 'stretch', sm: 'center' }, justifyContent: 'space-between' }}>
          <ToggleButtonGroup
            exclusive
            size="small"
            value={range}
            onChange={(_, value: Range | null) => value && setRange(value)}
            aria-label="History time range"
            sx={{ alignSelf: { xs: 'stretch', sm: 'auto' }, '& .MuiToggleButton-root': { flex: { xs: 1, sm: 'initial' }, px: { xs: 0.75, sm: 1.5 } } }}
          >
            {ranges.map((item) => <ToggleButton key={item.value} value={item.value}>{item.label}</ToggleButton>)}
          </ToggleButtonGroup>
          <Stack direction="row" spacing={0.75} sx={{ alignItems: 'center', color: 'text.secondary' }}>
            <AccessTimeIcon fontSize="small" />
            <Typography variant="caption">{filteredCount} readings · {batteryName}</Typography>
          </Stack>
        </Stack>

        {loading ? (
          <Skeleton variant="rounded" height={230} />
        ) : error ? (
          <Alert
            severity="error"
            action={<Button color="inherit" size="small" onClick={() => setRetry((count) => count + 1)}>Retry</Button>}
          >
            Could not load voltage history: {error}
          </Alert>
        ) : filteredCount === 0 ? (
          <Box sx={{ minHeight: 210, display: 'grid', placeItems: 'center', textAlign: 'center', px: 2, border: 1, borderColor: 'divider', borderRadius: 2, bgcolor: 'action.hover' }}>
            <Box>
              <Typography sx={{ fontWeight: 600 }}>No readings for this time range</Typography>
              <Typography variant="body2" color="text.secondary" sx={{ mt: 0.5 }}>
                {samples.length > 0 ? 'Choose a wider range to see older readings.' : 'History appears here as the device records valid battery readings.'}
              </Typography>
            </Box>
          </Box>
        ) : (
          <VoltageChart samples={samples} range={range} />
        )}
      </Stack>
    </Card>
  );
};
