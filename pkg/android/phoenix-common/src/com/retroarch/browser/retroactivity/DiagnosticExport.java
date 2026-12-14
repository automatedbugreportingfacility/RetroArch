/* SPDX-License-Identifier: GPL-3.0-or-later */
package com.retroarch.browser.retroactivity;

import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.MediaStore;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.util.UUID;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** Call on a worker only, after native recording stops and closes its files. */
public final class DiagnosticExport {
    private DiagnosticExport() {}

    /** Source must be an app-private staging directory. No arbitrary paths
     * or recursive traversal. Only these explicitly permitted files go out. */
    public static Uri export(Context context, File staging) throws IOException {
        if (Build.VERSION.SDK_INT < 29) {
            throw new IOException("Downloads export requires Android 10+");
        }
        File cache = context.getCacheDir().getCanonicalFile();
        File dir = staging.getCanonicalFile();
        if (!dir.getPath().startsWith(cache.getPath() + File.separator)) {
            throw new IOException("Invalid staging directory");
        }
        String[] names = {"metadata.json", "trace.csv", "frames.csv", "presentation.csv", "events.csv"};
        if (!new File(dir, "metadata.json").isFile() ||
            !(new File(dir, "trace.csv").isFile() || new File(dir, "frames.csv").isFile())) {
            throw new IOException("Incomplete diagnostic data");
        }
        ContentResolver resolver = context.getContentResolver();
        ContentValues values = new ContentValues();
        values.put(MediaStore.MediaColumns.DISPLAY_NAME,
            "retroarch_" + System.currentTimeMillis() + "_" + UUID.randomUUID().toString().substring(0,8) + ".zip");
        values.put(MediaStore.MediaColumns.MIME_TYPE, "application/zip");
        values.put(MediaStore.MediaColumns.RELATIVE_PATH,
            Environment.DIRECTORY_DOWNLOADS + "/RetroArch-Diagnostics/");
        values.put(MediaStore.MediaColumns.IS_PENDING, 1);
        Uri uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
        if (uri == null) throw new IOException("Cannot create Downloads entry");
        boolean published = false;
        try {
            OutputStream output = resolver.openOutputStream(uri, "w");
            if (output == null) throw new IOException("Cannot open Downloads entry");
            try (OutputStream raw = output; ZipOutputStream zip = new ZipOutputStream(raw)) {
                byte[] buffer = new byte[65536];
                for (String name : names) {
                    File f = new File(dir, name);
                    if (!f.isFile()) continue;
                    if (!f.getCanonicalFile().getParentFile().equals(dir))
                        throw new IOException("Unexpected staging file path");
                    zip.putNextEntry(new ZipEntry(name));
                    try (FileInputStream in = new FileInputStream(f)) {
                        int n;
                        while ((n = in.read(buffer)) != -1) zip.write(buffer, 0, n);
                    }
                    zip.closeEntry();
                }
            }
            ContentValues ready = new ContentValues();
            ready.put(MediaStore.MediaColumns.IS_PENDING, 0);
            if (resolver.update(uri, ready, null, null) != 1)
                throw new IOException("Cannot publish Downloads entry");
            published = true;
            return uri;
        } finally {
            if (!published) {
                try { resolver.delete(uri, null, null); } catch (RuntimeException ignored) {}
            }
        }
    }
}
