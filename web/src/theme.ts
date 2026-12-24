import { createTheme } from '@mui/material/styles';

// Light or dark follows the system setting. System fonts only: the page must
// work on a network without internet access.
export const theme = createTheme({
  cssVariables: true,
  colorSchemes: {
    light: {
      palette: {
        primary: { main: '#0F3376' },
        background: { default: '#F3F5F9' },
      },
    },
    dark: {
      palette: {
        primary: { main: '#9DB8F2' },
        background: { default: '#0E131C', paper: '#171E2A' },
      },
    },
  },
  shape: { borderRadius: 12 },
  typography: {
    fontFamily: 'system-ui, -apple-system, "Segoe UI", Roboto, Arial, sans-serif',
    button: { textTransform: 'none', fontWeight: 600 },
  },
});
