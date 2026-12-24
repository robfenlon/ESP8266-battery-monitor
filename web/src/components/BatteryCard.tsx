import BoltIcon from '@mui/icons-material/Bolt';
import CheckCircleIcon from '@mui/icons-material/CheckCircle';
import EditIcon from '@mui/icons-material/Edit';
import Box from '@mui/material/Box';
import Button from '@mui/material/Button';
import Card from '@mui/material/Card';
import Chip from '@mui/material/Chip';
import Dialog from '@mui/material/Dialog';
import DialogActions from '@mui/material/DialogActions';
import DialogContent from '@mui/material/DialogContent';
import DialogTitle from '@mui/material/DialogTitle';
import IconButton from '@mui/material/IconButton';
import LinearProgress from '@mui/material/LinearProgress';
import Stack from '@mui/material/Stack';
import TextField from '@mui/material/TextField';
import Tooltip from '@mui/material/Tooltip';
import Typography from '@mui/material/Typography';
import { useState } from 'react';
import { batteryHealth, gaugePercent } from '../battery';

interface Props {
  name: string;
  voltage: number | null;
  /** On the charging path, whether or not the charger is on. */
  selected: boolean;
  charging: boolean;
  nextUp?: boolean;
  disabled: boolean;
  /** Renaming only needs a connection to the device, not relay readiness. */
  renameDisabled: boolean;
  loading: boolean;
  onSelect: () => void;
  /** Resolves to true when the new name was saved. */
  onRename: (name: string) => Promise<boolean>;
}

export const BatteryCard = ({
  name,
  voltage,
  selected,
  charging,
  nextUp,
  disabled,
  renameDisabled,
  loading,
  onSelect,
  onRename,
}: Props) => {
  const health = batteryHealth(voltage);
  const [renameOpen, setRenameOpen] = useState(false);
  const [draftName, setDraftName] = useState(name);
  const [saving, setSaving] = useState(false);

  const trimmedName = draftName.trim();
  const nameInvalid = trimmedName.length === 0 || trimmedName.length > 32;

  const openRename = () => {
    setDraftName(name);
    setRenameOpen(true);
  };

  const handleSave = async () => {
    if (nameInvalid || saving) return;
    setSaving(true);
    const saved = await onRename(trimmedName);
    setSaving(false);
    if (saved) setRenameOpen(false);
  };

  return (
    <>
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
          <Stack direction="row" spacing={0.5} sx={{ alignItems: 'center', justifyContent: 'space-between' }}>
            <Stack direction="row" spacing={0.5} sx={{ alignItems: 'center', minWidth: 0 }}>
              <Typography component="h3" noWrap title={name} sx={{ fontWeight: 600, minWidth: 0 }}>
                {name}
              </Typography>
              <Tooltip title="Rename battery">
                <span>
                  <IconButton
                    size="small"
                    aria-label={`Rename ${name}`}
                    disabled={renameDisabled}
                    onClick={openRename}
                  >
                    <EditIcon fontSize="small" />
                  </IconButton>
                </span>
              </Tooltip>
            </Stack>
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
                {nextUp ? 'Select (Next up)' : 'Select'}
              </Button>
            </Box>
          )}
        </Stack>
      </Card>

      <Dialog
        open={renameOpen}
        onClose={() => !saving && setRenameOpen(false)}
        maxWidth="xs"
        fullWidth
        aria-labelledby="rename-battery-title"
      >
        <DialogTitle id="rename-battery-title">Rename {name}</DialogTitle>
        <DialogContent>
          <TextField
            autoFocus
            fullWidth
            label="Battery name"
            value={draftName}
            onChange={(event) => setDraftName(event.target.value)}
            onKeyDown={(event) => {
              if (event.key === 'Enter') void handleSave();
            }}
            error={trimmedName.length > 32}
            helperText={
              trimmedName.length > 32
                ? 'Name must be 32 characters or fewer.'
                : `${trimmedName.length}/32`
            }
            sx={{ mt: 1 }}
          />
        </DialogContent>
        <DialogActions sx={{ px: 3, pb: 2 }}>
          <Button color="inherit" disabled={saving} onClick={() => setRenameOpen(false)}>
            Cancel
          </Button>
          <Button variant="contained" disabled={nameInvalid || saving} loading={saving} onClick={handleSave}>
            Save name
          </Button>
        </DialogActions>
      </Dialog>
    </>
  );
};
