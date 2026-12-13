package com.fatalproject.recomp;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.app.ProgressDialog;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.provider.Settings;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.Toast;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

public class MainActivity extends Activity implements SurfaceHolder.Callback {
    static {
        System.loadLibrary("FatalProject");
    }

    private static final int REQ_STORAGE_PERM = 1001;
    private static final int REQ_MANAGE_ALL_FILES = 1002;
    private static final int REQ_PICK_ROM = 1003;

    private SurfaceView surfaceView;
    private File baseDir;
    private boolean initialized = false;
    private boolean romPromptShown = false;

    private final BroadcastReceiver batteryReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            int tenths = intent.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, -1);
            if (tenths > 0) {
                nativeSetBatteryTemp(tenths / 10.0f);
            }
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }

        surfaceView = new SurfaceView(this);
        surfaceView.getHolder().addCallback(this);
        surfaceView.setFocusable(true);
        surfaceView.setFocusableInTouchMode(true);
        setContentView(surfaceView);
        hideSystemUi();

        IntentFilter filter = new IntentFilter(Intent.ACTION_BATTERY_CHANGED);
        Intent sticky = registerReceiver(batteryReceiver, filter);
        if (sticky != null) {
            int tenths = sticky.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, -1);
            if (tenths > 0) nativeSetBatteryTemp(tenths / 10.0f);
        }

        ensureStorageAndStart();
    }

    private boolean hasSharedStorageAccess() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            return Environment.isExternalStorageManager();
        }
        return checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    private void ensureStorageAndStart() {
        if (hasSharedStorageAccess()) {
            initWorkspace(new File(Environment.getExternalStorageDirectory(), "Fatal-Project"));
            return;
        }
        new AlertDialog.Builder(this)
                .setTitle("Carpeta Fatal-Project")
                .setMessage("Fatal Project guardara tu ROM, partidas (saves), configuracion (config) y texturas en:\n\n"
                        + "/storage/emulated/0/Fatal-Project/\n\n"
                        + "Asi no perderas tus partidas ni ajustes si desinstalas o actualizas la app.\n\n"
                        + "Concede acceso al almacenamiento para crear y usar esta carpeta.")
                .setCancelable(false)
                .setPositiveButton("Conceder permiso", (d, w) -> requestSharedStoragePermission())
                .setNegativeButton("Usar carpeta interna", (d, w) -> {
                    File fallback = getExternalFilesDir(null);
                    if (fallback == null) fallback = getFilesDir();
                    initWorkspace(new File(fallback, "Fatal-Project"));
                })
                .show();
    }

    private void requestSharedStoragePermission() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            try {
                Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION);
                intent.setData(Uri.parse("package:" + getPackageName()));
                startActivityForResult(intent, REQ_MANAGE_ALL_FILES);
            } catch (Exception e) {
                Intent intent = new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION);
                startActivityForResult(intent, REQ_MANAGE_ALL_FILES);
            }
        } else {
            requestPermissions(new String[]{
                    Manifest.permission.READ_EXTERNAL_STORAGE,
                    Manifest.permission.WRITE_EXTERNAL_STORAGE
            }, REQ_STORAGE_PERM);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == REQ_STORAGE_PERM) {
            if (hasSharedStorageAccess()) {
                initWorkspace(new File(Environment.getExternalStorageDirectory(), "Fatal-Project"));
            } else {
                File fallback = getExternalFilesDir(null);
                if (fallback == null) fallback = getFilesDir();
                initWorkspace(new File(fallback, "Fatal-Project"));
            }
        }
    }

    private void initWorkspace(File dir) {
        baseDir = dir;
        baseDir.mkdirs();
        new File(baseDir, "config").mkdirs();
        new File(baseDir, "saves").mkdirs();
        new File(baseDir, "textures").mkdirs();
        new File(baseDir, "textures extracted").mkdirs();

        if (!initialized) {
            initialized = true;
            nativeInit(baseDir.getAbsolutePath());
        }

        if (!hasRomInDir(baseDir) && !romPromptShown) {
            romPromptShown = true;
            showRomPickerDialog();
        } else {
            nativeOnRomReady();
        }
    }

    private boolean hasRomInDir(File dir) {
        if (dir == null || !dir.isDirectory()) return false;
        File[] list = dir.listFiles();
        if (list != null) {
            for (File f : list) {
                String n = f.getName().toLowerCase();
                if (f.isFile() && (n.endsWith(".iso") || n.endsWith(".xiso") || n.equals("default.xbe"))) {
                    return true;
                }
            }
        }
        File assets = new File(dir, "assets");
        if (assets.isDirectory()) {
            File[] alist = assets.listFiles();
            if (alist != null) {
                for (File f : alist) {
                    String n = f.getName().toLowerCase();
                    if (f.isFile() && (n.endsWith(".iso") || n.endsWith(".xiso") || n.equals("default.xbe"))) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    private void showRomPickerDialog() {
        new AlertDialog.Builder(this)
                .setTitle("Fatal Project â€” Seleccionar ROM")
                .setMessage("No se encontro la ROM de Fatal Project en:\n"
                        + baseDir.getAbsolutePath() + "\n\n"
                        + "Selecciona tu archivo .iso / .xiso de Xbox.\n"
                        + "Se movera automaticamente dentro de la carpeta Fatal-Project.")
                .setCancelable(false)
                .setPositiveButton("Seleccionar ROM...", (d, w) -> openRomFilePicker())
                .setNegativeButton("Cerrar aviso", (d, w) -> hideSystemUi())
                .show();
    }

    private void openRomFilePicker() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        startActivityForResult(intent, REQ_PICK_ROM);
    }

    private String queryDisplayName(Uri uri) {
        String name = "FatalProject.iso";
        try (Cursor c = getContentResolver().query(uri, null, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0) {
                    String v = c.getString(idx);
                    if (v != null && !v.isEmpty()) name = v;
                }
            }
        } catch (Exception ignored) {
        }
        return name;
    }

    private void importAndMoveRom(Uri uri) {
        final String fileName = queryDisplayName(uri);
        final File dst = new File(baseDir, fileName);

        final ProgressDialog progress = new ProgressDialog(this);
        progress.setTitle("Moviendo ROM");
        progress.setMessage("Pasando " + fileName + " a Fatal-Project...");
        progress.setIndeterminate(true);
        progress.setCancelable(false);
        progress.show();

        new Thread(() -> {
            boolean ok = false;
            try (InputStream in = getContentResolver().openInputStream(uri);
                 FileOutputStream out = new FileOutputStream(dst)) {
                if (in != null) {
                    byte[] buf = new byte[1024 * 1024];
                    int r;
                    while ((r = in.read(buf)) > 0) {
                        out.write(buf, 0, r);
                    }
                    out.flush();
                    ok = true;
                }
            } catch (Exception e) {
                dst.delete();
            }

            if (ok) {
                // Attempt to delete original document so the ROM is moved rather than duplicated
                try {
                    DocumentsContract.deleteDocument(getContentResolver(), uri);
                } catch (Exception ignored) {
                }
            }

            final boolean success = ok;
            runOnUiThread(() -> {
                progress.dismiss();
                hideSystemUi();
                if (success) {
                    Toast.makeText(this, "ROM lista en Fatal-Project/" + fileName, Toast.LENGTH_LONG).show();
                    nativeOnRomReady();
                } else {
                    Toast.makeText(this, "Error al mover la ROM. Intenta nuevamente.", Toast.LENGTH_LONG).show();
                    showRomPickerDialog();
                }
            });
        }).start();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_MANAGE_ALL_FILES) {
            if (hasSharedStorageAccess()) {
                initWorkspace(new File(Environment.getExternalStorageDirectory(), "Fatal-Project"));
            } else {
                File fallback = getExternalFilesDir(null);
                if (fallback == null) fallback = getFilesDir();
                initWorkspace(new File(fallback, "Fatal-Project"));
            }
        } else if (requestCode == REQ_PICK_ROM) {
            if (resultCode == RESULT_OK && data != null && data.getData() != null) {
                importAndMoveRom(data.getData());
            } else {
                hideSystemUi();
            }
        }
    }

    private void hideSystemUi() {
        View decor = getWindow().getDecorView();
        decor.setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUi();
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemUi();
        nativeOnResume();
    }

    @Override
    protected void onPause() {
        nativeOnPause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        try {
            unregisterReceiver(batteryReceiver);
        } catch (Exception ignored) {
        }
        nativeOnDestroy();
        super.onDestroy();
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        nativeOnSurfaceCreated(holder.getSurface());
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        nativeOnSurfaceChanged(holder.getSurface(), width, height);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        nativeOnSurfaceDestroyed();
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_MOVE) {
            int count = event.getPointerCount();
            for (int i = 0; i < count; i++) {
                nativeOnTouch(event.getPointerId(i), 2, event.getX(i), event.getY(i));
            }
        } else if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            int idx = event.getActionIndex();
            nativeOnTouch(event.getPointerId(idx), 0, event.getX(idx), event.getY(idx));
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            int idx = event.getActionIndex();
            nativeOnTouch(event.getPointerId(idx), 1, event.getX(idx), event.getY(idx));
        } else if (action == MotionEvent.ACTION_CANCEL) {
            nativeOnTouch(-1, 3, 0, 0);
        }
        return true;
    }

    private static boolean isGamepadSource(int source) {
        return (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                || (source & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD;
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        int keyCode = event.getKeyCode();
        if (keyCode == KeyEvent.KEYCODE_HOME
                || keyCode == KeyEvent.KEYCODE_VOLUME_UP
                || keyCode == KeyEvent.KEYCODE_VOLUME_DOWN
                || keyCode == KeyEvent.KEYCODE_VOLUME_MUTE) {
            return super.dispatchKeyEvent(event);
        }
        if (isGamepadSource(event.getSource()) || KeyEvent.isGamepadButton(keyCode)) {
            boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
            if (event.getAction() == KeyEvent.ACTION_DOWN || event.getAction() == KeyEvent.ACTION_UP) {
                nativeOnGamepadKey(keyCode, down);
                return true;
            }
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if ((event.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                && event.getAction() == MotionEvent.ACTION_MOVE) {
            float lx = event.getAxisValue(MotionEvent.AXIS_X);
            float ly = event.getAxisValue(MotionEvent.AXIS_Y);
            float rx = event.getAxisValue(MotionEvent.AXIS_Z);
            float ry = event.getAxisValue(MotionEvent.AXIS_RZ);
            if (Math.abs(rx) < 0.01f && Math.abs(ry) < 0.01f) {
                float altRx = event.getAxisValue(MotionEvent.AXIS_RX);
                float altRy = event.getAxisValue(MotionEvent.AXIS_RY);
                if (Math.abs(altRx) > 0.01f || Math.abs(altRy) > 0.01f) {
                    rx = altRx;
                    ry = altRy;
                }
            }
            float lt = Math.max(event.getAxisValue(MotionEvent.AXIS_LTRIGGER),
                    event.getAxisValue(MotionEvent.AXIS_BRAKE));
            float rt = Math.max(event.getAxisValue(MotionEvent.AXIS_RTRIGGER),
                    event.getAxisValue(MotionEvent.AXIS_GAS));
            float hatX = event.getAxisValue(MotionEvent.AXIS_HAT_X);
            float hatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y);
            nativeOnGamepadAxes(lx, ly, rx, ry, lt, rt, hatX, hatY);
            return true;
        }
        return super.dispatchGenericMotionEvent(event);
    }

    private static native void nativeInit(String dataDir);
    private static native void nativeOnRomReady();
    private static native void nativeOnSurfaceCreated(Surface surface);
    private static native void nativeOnSurfaceChanged(Surface surface, int width, int height);
    private static native void nativeOnSurfaceDestroyed();
    private static native void nativeOnTouch(int pointerId, int action, float x, float y);
    private static native void nativeOnGamepadKey(int keyCode, boolean down);
    private static native void nativeOnGamepadAxes(float lx, float ly, float rx, float ry, float lt, float rt, float hatX, float hatY);
    private static native void nativeSetBatteryTemp(float tempC);
    private static native void nativeOnResume();
    private static native void nativeOnPause();
    private static native void nativeOnDestroy();
}
