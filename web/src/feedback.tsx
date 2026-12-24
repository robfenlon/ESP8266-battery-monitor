import Alert from '@mui/material/Alert';
import Button from '@mui/material/Button';
import Dialog from '@mui/material/Dialog';
import DialogActions from '@mui/material/DialogActions';
import DialogContent from '@mui/material/DialogContent';
import DialogContentText from '@mui/material/DialogContentText';
import DialogTitle from '@mui/material/DialogTitle';
import Snackbar from '@mui/material/Snackbar';
import { createContext, useCallback, useContext, useMemo, useRef, useState, type ReactNode } from 'react';

interface ConfirmOptions {
  title: string;
  message: string;
  confirmText: string;
  color?: 'primary' | 'warning' | 'error';
}

type Severity = 'success' | 'error';

interface Feedback {
  /** Resolves to true when the user confirms. */
  confirm: (options: ConfirmOptions) => Promise<boolean>;
  notify: (severity: Severity, message: string) => void;
}

const FeedbackContext = createContext<Feedback | null>(null);

export const useFeedback = () => {
  const feedback = useContext(FeedbackContext);
  if (!feedback) throw new Error('useFeedback must be used inside FeedbackProvider');
  return feedback;
};

export const FeedbackProvider = ({ children }: { children: ReactNode }) => {
  // Content stays set after closing so that it does not vanish mid-animation.
  const [options, setOptions] = useState<ConfirmOptions | null>(null);
  const [dialogOpen, setDialogOpen] = useState(false);
  const resolver = useRef<((confirmed: boolean) => void) | null>(null);

  const [toast, setToast] = useState<{ severity: Severity; message: string } | null>(null);
  const [toastOpen, setToastOpen] = useState(false);

  const confirm = useCallback((next: ConfirmOptions) => {
    setOptions(next);
    setDialogOpen(true);
    return new Promise<boolean>((resolve) => {
      resolver.current = resolve;
    });
  }, []);

  const notify = useCallback((severity: Severity, message: string) => {
    setToast({ severity, message });
    setToastOpen(true);
  }, []);

  const answer = (confirmed: boolean) => {
    setDialogOpen(false);
    resolver.current?.(confirmed);
    resolver.current = null;
  };

  const feedback = useMemo(() => ({ confirm, notify }), [confirm, notify]);

  return (
    <FeedbackContext.Provider value={feedback}>
      {children}

      <Dialog
        open={dialogOpen}
        onClose={() => answer(false)}
        maxWidth="xs"
        fullWidth
        aria-labelledby="confirm-title"
        aria-describedby="confirm-message"
      >
        <DialogTitle id="confirm-title">{options?.title}</DialogTitle>
        <DialogContent>
          <DialogContentText id="confirm-message">{options?.message}</DialogContentText>
        </DialogContent>
        <DialogActions sx={{ px: 3, pb: 2 }}>
          <Button color="inherit" autoFocus onClick={() => answer(false)}>
            Cancel
          </Button>
          <Button variant="contained" color={options?.color ?? 'primary'} onClick={() => answer(true)}>
            {options?.confirmText}
          </Button>
        </DialogActions>
      </Dialog>

      <Snackbar
        open={toastOpen}
        autoHideDuration={toast?.severity === 'error' ? 10_000 : 4_000}
        onClose={(_, reason) => reason !== 'clickaway' && setToastOpen(false)}
        anchorOrigin={{ vertical: 'bottom', horizontal: 'center' }}
      >
        <Alert severity={toast?.severity} variant="filled" onClose={() => setToastOpen(false)}>
          {toast?.message}
        </Alert>
      </Snackbar>
    </FeedbackContext.Provider>
  );
};
