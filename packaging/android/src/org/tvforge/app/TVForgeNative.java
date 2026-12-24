// SPDX-License-Identifier: GPL-3.0-or-later
//
// Android services used by the TVForge native code (see
// src/platform/AndroidPlatform.cpp): HackRF USB access and content:// files.
package org.tvforge.app;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbManager;
import android.net.Uri;
import android.os.Build;
import android.os.ParcelFileDescriptor;
import android.view.WindowManager;

public final class TVForgeNative {
    private static final String ACTION_USB_PERMISSION = "org.tvforge.app.USB_PERMISSION";
    private static UsbDeviceConnection sConnection;

    private TVForgeNative() {}

    // HackRF One, Jawbreaker and rad1o (Great Scott Gadgets vendor id)
    private static boolean isHackRf(UsbDevice d) {
        final int pid = d.getProductId();
        return d.getVendorId() == 0x1d50 && (pid == 0x6089 || pid == 0x604b || pid == 0xcc15);
    }

    private static UsbManager usb(Context ctx) {
        return (UsbManager) ctx.getSystemService(Context.USB_SERVICE);
    }

    // One "device name <TAB> product name" line per HackRF plugged in
    public static String listHackRf(Context ctx) {
        final StringBuilder sb = new StringBuilder();
        try {
            for (UsbDevice d : usb(ctx).getDeviceList().values()) {
                if (!isHackRf(d))
                    continue;
                String product = d.getProductName();
                if (product == null)
                    product = "HackRF";
                sb.append(d.getDeviceName()).append('\t').append(product).append('\n');
            }
        } catch (Exception e) {
            // no USB host support
        }
        return sb.toString();
    }

    // File descriptor of the first HackRF, -2 when the user has just been
    // asked for the permission, -1 when there is none.
    public static synchronized int openHackRf(Context ctx) {
        try {
            final UsbManager m = usb(ctx);
            for (UsbDevice d : m.getDeviceList().values()) {
                if (!isHackRf(d))
                    continue;
                if (!m.hasPermission(d)) {
                    final Intent intent = new Intent(ACTION_USB_PERMISSION);
                    intent.setPackage(ctx.getPackageName());
                    final int flags = Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0;
                    m.requestPermission(d, PendingIntent.getBroadcast(ctx, 0, intent, flags));
                    return -2;
                }
                closeHackRf();
                sConnection = m.openDevice(d);
                return sConnection == null ? -1 : sConnection.getFileDescriptor();
            }
        } catch (Exception e) {
            return -1;
        }
        return -1;
    }

    public static synchronized void closeHackRf() {
        if (sConnection != null) {
            sConnection.close();
            sConnection = null;
        }
    }

    // Detached file descriptor for a content:// URI, -1 on error
    public static int openContent(Context ctx, String uri, String mode) {
        try {
            final Uri u = Uri.parse(uri);
            try {
                final int flags = mode.startsWith("r")
                        ? Intent.FLAG_GRANT_READ_URI_PERMISSION
                        : Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
                // keep the access across restarts when the picker allows it
                ctx.getContentResolver().takePersistableUriPermission(u, flags);
            } catch (Exception e) {
                // not persistable: fine for this session
            }
            final ParcelFileDescriptor pfd = ctx.getContentResolver().openFileDescriptor(u, mode);
            return pfd == null ? -1 : pfd.detachFd();
        } catch (Exception e) {
            return -1;
        }
    }

    // Keeps the screen on while transmitting (the system would otherwise
    // suspend the app, and the camera, after the screen timeout)
    public static void keepScreenOn(Context ctx, final boolean on) {
        if (!(ctx instanceof Activity))
            return;
        final Activity a = (Activity) ctx;
        a.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (on)
                    a.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                else
                    a.getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            }
        });
    }
}
