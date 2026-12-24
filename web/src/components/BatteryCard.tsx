import BoltIcon from '@mui/icons-material/Bolt';
import CheckCircleIcon from '@mui/icons-material/CheckCircle';
import Box from '@mui/material/Box';
import Button from '@mui/material/Button';
import Card from '@mui/material/Card';
import Chip from '@mui/material/Chip';
import LinearProgress from '@mui/material/LinearProgress';
import Stack from '@mui/material/Stack';
import Typography from '@mui/material/Typography';
import { batteryHealth, gaugePercent } from '../battery';

interface Props {
  name: string;
  voltage: number | null;
  /** On the charging path, whether or not the charger is on. */
  selected: boolean;
  charging: boolean;
  disabled: boolean;
  loading: boolean;
  onSelect: () => void;
}

export const BatteryCard = ({ name, voltage, selected, charging, disabled, loading, onSelect }: Props) => {
  const health = batteryHealth(voltage);

  return (
    <Card
      component="article"
      aria-label={name}
      variant="outlined"
      sx={{
        p: 2,
        borderColor: selected ? 'primary.main' : undefined,
        boxShadow: selected ? (theme) => `inset 0 0 0 1px ${theme.vars!.palette.primary.main}` : undefined,
      }}
    >
      <Stack spacing={1.5}>
        <Stack direction="row" spacing={1} sx={{ alignItems: 'center', justifyContent: 'space-between' }}>
          <Typography component="h3" noWrap title={name} sx={{ fontWeight: 600 }}>
            {name}
          </Typography>
          <Chip size="small" label={health.label} color={health.color} />
        </Stack>

        <Typography variant="h4" component="p" sx={{ fontWeight: 700, fontVariantNumeric: 'tabular-nums' }}>
          {voltage === null ? '–' : voltage.toFixed(2)}
          <Typography component="span" sx={{ color: 'text.secondary' }}>
            {' V'}
          </Typography>
        </Typography>

        {/* Decorative: the voltage above says the same thing. */}
        <LinearProgress
          aria-hidden
          variant="determinate"
          value={gaugePercent(voltage)}
          color={health.color === 'default' ? 'inherit' : health.color}
          sx={{ height: 6, borderRadius: 3 }}
        />

        {selected ? (
          <Stack direction="row" spacing={1} sx={{ alignItems: 'center', minHeight: 36, color: 'primary.main' }}>
            {charging ? <BoltIcon fontSize="small" /> : <CheckCircleIcon fontSize="small" />}
            <Typography variant="body2" sx={{ fontWeight: 600 }}>
              {charging ? 'Charging' : 'Selected'}
            </Typography>
          </Stack>
        ) : (
          <Box>
            <Button
              variant="outlined"
              fullWidth
              disabled={disabled}
              loading={loading}
              onClick={onSelect}
              aria-label={`Select ${name}`}
            >
              Select
            </Button>
          </Box>
        )}
      </Stack>
    </Card>
  );
};
