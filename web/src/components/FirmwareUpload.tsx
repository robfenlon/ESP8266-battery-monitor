import UploadFileIcon from '@mui/icons-material/UploadFile';
import Alert from '@mui/material/Alert';
import Box from '@mui/material/Box';
import Button from '@mui/material/Button';
import LinearProgress from '@mui/material/LinearProgress';
import Stack from '@mui/material/Stack';
import Typography from '@mui/material/Typography';
import { useRef, useState, type ChangeEvent } from 'react';
import { errorMessage, uploadFirmware, waitForRestart } from '../api';

type UploadState =
  | { step: 'idle' }
  | { step: 'uploading'; percent: number }
  | { step: 'done'; severity: 'success' | 'error'; message: string };

const Code = ({ children }: { children: string }) => (
  <Box
    component="code"
    sx={{ px: 1.5, py: 1, borderRadius: 1, bgcolor: 'action.hover', fontFamily: 'monospace', overflowWrap: 'anywhere' }}
  >
    {children}
  </Box>
);

export const FirmwareUpload = () => {
  const fileInput = useRef<HTMLInputElement>(null);
  const [file, setFile] = useState<File | null>(null);
  const [upload, setUpload] = useState<UploadState>({ step: 'idle' });
  const uploading = upload.step === 'uploading';

  const handleFileChange = (event: ChangeEvent<HTMLInputElement>) => {
    const chosen = event.target.files?.[0];
    event.target.value = ''; // Lets the same file be chosen again after a rebuild.
    if (!chosen) return;

    if (chosen.name.toLowerCase().endsWith('.bin')) {
      setFile(chosen);
      setUpload({ step: 'idle' });
    } else {
      setFile(null);
      setUpload({ step: 'done', severity: 'error', message: 'Select a valid .bin firmware file.' });
    }
  };

  const handleUpload = async () => {
    if (!file) return;
    setUpload({ step: 'uploading', percent: 0 });
    try {
      const message = await uploadFirmware(file, (percent) => setUpload({ step: 'uploading', percent }));
      setUpload({ step: 'done', severity: 'success', message: `${message} This page will reload.` });
      setFile(null);
      await waitForRestart();
      window.location.reload(); // The new firmware may contain a new version of this page.
    } catch (error) {
      setUpload({ step: 'done', severity: 'error', message: errorMessage(error) });
    }
  };

  return (
    <Stack component="section" spacing={1.5}>
      <Typography variant="subtitle1" component="h3" sx={{ fontWeight: 600 }}>
        Firmware update
      </Typography>
      <Typography variant="body2" sx={{ color: 'text.secondary' }}>
        Choose a firmware .bin file, which also contains this web page. The charger turns off first, and the
        monitor restarts after a successful update.
      </Typography>
      <Typography variant="body2" sx={{ color: 'text.secondary' }}>
        To build the file, run this command in the project folder. It needs PlatformIO and Node.js, and builds the
        web page and the firmware together:
      </Typography>
      <Code>pio run</Code>
      <Typography variant="body2" sx={{ color: 'text.secondary' }}>
        Then choose this file from the project folder:
      </Typography>
      <Code>.pio/build/d1_r1/firmware.bin</Code>

      <input
        ref={fileInput}
        type="file"
        accept=".bin,application/octet-stream"
        hidden
        onChange={handleFileChange}
      />
      <Button
        variant="outlined"
        startIcon={<UploadFileIcon />}
        disabled={uploading}
        onClick={() => fileInput.current?.click()}
        sx={{ overflowWrap: 'anywhere' }}
      >
        {file ? `${file.name} (${Math.ceil(file.size / 1024)} KB)` : 'Choose file'}
      </Button>
      <Button variant="contained" disabled={!file || uploading} onClick={handleUpload}>
        {uploading ? `Uploading… ${upload.percent}%` : 'Upload firmware'}
      </Button>

      {uploading && (
        <LinearProgress variant="determinate" value={upload.percent} aria-label="Firmware upload progress" />
      )}
      {upload.step === 'done' && <Alert severity={upload.severity}>{upload.message}</Alert>}
    </Stack>
  );
};
