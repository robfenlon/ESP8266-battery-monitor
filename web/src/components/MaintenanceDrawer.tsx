import CloseIcon from '@mui/icons-material/Close';
import Box from '@mui/material/Box';
import Divider from '@mui/material/Divider';
import Drawer from '@mui/material/Drawer';
import IconButton from '@mui/material/IconButton';
import Stack from '@mui/material/Stack';
import Typography from '@mui/material/Typography';
import { FirmwareUpload } from './FirmwareUpload';
import { SdCardControl } from './SdCardControl';

interface Props {
  open: boolean;
  onClose: () => void;
}

// keepMounted preserves upload progress when the drawer is closed and reopened.
export const MaintenanceDrawer = ({ open, onClose }: Props) => (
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
        <FirmwareUpload />
        <Divider />
        <SdCardControl />
      </Stack>
    </Box>
  </Drawer>
);
