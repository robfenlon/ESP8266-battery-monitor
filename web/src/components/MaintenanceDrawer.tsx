import CloseIcon from '@mui/icons-material/Close';
import Box from '@mui/material/Box';
import Button from '@mui/material/Button';
import Divider from '@mui/material/Divider';
import Drawer from '@mui/material/Drawer';
import FormControlLabel from '@mui/material/FormControlLabel';
import IconButton from '@mui/material/IconButton';
import Stack from '@mui/material/Stack';
import Switch from '@mui/material/Switch';
import Typography from '@mui/material/Typography';
import { useState } from 'react';
import { DeviceLogsDialog } from './DeviceLogsDialog';
import { FirmwareUpload } from './FirmwareUpload';

interface Props {
  }) => {
    const [logsOpen, setLogsOpen] = useState(false);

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
                checked={chargerOverrideOff}
                disabled={overrideDisabled}
                onChange={(event) => onOverrideChange(event.target.checked)}
              />
            }
          />
        </Stack>

        <Divider />
        <FirmwareUpload />
      </Stack>
    </Box>
  </Drawer>
);
