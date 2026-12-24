import Button from '@mui/material/Button';
import Stack from '@mui/material/Stack';
import Typography from '@mui/material/Typography';
import { useState } from 'react';
import { errorMessage, formatSdCard } from '../api';
import { useFeedback } from '../feedback';

export const SdCardControl = () => {
  const { confirm, notify } = useFeedback();
  const [busy, setBusy] = useState(false);

  const handleFormat = async () => {
    const confirmed = await confirm({
      title: 'Format the SD card?',
      message: 'This permanently erases every file on the card, including voltage history and battery names.',
      confirmText: 'Erase and format',
      color: 'error',
    });
    if (!confirmed) return;

    setBusy(true);
    try {
      notify('success', await formatSdCard());
    } catch (error) {
      notify('error', `SD format failed: ${errorMessage(error)}`);
    } finally {
      setBusy(false);
    }
  };

  return (
    <Stack component="section" spacing={1.5}>
      <Typography variant="subtitle1" component="h3" sx={{ fontWeight: 600 }}>
        SD card
      </Typography>
      <Typography variant="body2" sx={{ color: 'text.secondary' }}>
        Formats the card as FAT/FAT32 and recreates the files the monitor needs.
      </Typography>
      <Button variant="outlined" color="error" loading={busy} onClick={handleFormat}>
        Format SD card
      </Button>
    </Stack>
  );
};
