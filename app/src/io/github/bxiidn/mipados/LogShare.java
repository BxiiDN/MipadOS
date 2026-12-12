// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.bxiidn.mipados;

import android.app.Activity;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.RandomAccessFile;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * The logs, for a problem's report: one ZIP archive, shared with what the user picks (the
 * settings' "share the logs", SettingsActivity), through LogProvider. In it: this device and
 * app (SettingsActivity.device), what files/ holds, ikernel's log and those of the GPU's host
 * and the firmware's preparation, the debugging files beside them, this app's logcat and iOS's
 * crash reports. A log is its last LOG_TAIL bytes: ikernel's grows for as long as iOS runs.
 */
final class LogShare {
    private static final long LOG_TAIL = 16L << 20, LOGCAT_TAIL = 4L << 20, CRASH_TAIL = 1L << 20;
    private static final int CRASH_REPORTS = 30;
    private static final String[] LOGS = {"ikernel.log", "gpu-host.log", "gpu-probe.log", "fwprep.log", "fwprep-job.log", "fwprep-registry.log", "boot-status.txt", "ikernel.prev.log"};
    private static final String[] SETTINGS = {"ikernel.args", "ikernel.run", "gpu-host.args"};
    private static final String[] CRASH_DIRS = {
        "root/private/var/mobile/Library/Logs/CrashReporter", "root/private/var/root/Library/Logs/CrashReporter",
    };

    private LogShare() {}

    /** Writes the archive (on a thread of the caller's: it reads megabytes) and returns it. */
    static File collect(Context c) throws IOException {
        File dir = LogProvider.dir(c);
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("no " + dir);
        File[] old = dir.listFiles();
        if (old != null) for (File f : old) f.delete();  // an archive is shared once

        String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.ROOT).format(new Date());
        File zip = new File(dir, "mipados-diagnostics-" + stamp + ".zip");
        File home = Kernel.home(c);
        try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(zip))) {
            text(out, "device.txt", "Collected " + new Date() + "\n\n" + SettingsActivity.device(c) + "\n" + listing(home));
            // MipadOS: what is running, and where each guest thread is (before ikernel.log is
            // read: the dump goes into it).
            text(out, "mipados/processes.txt", processes(true));
            for (String name : LOGS) tail(out, name, new File(home, name), LOG_TAIL);
            for (String name : SETTINGS) tail(out, name, new File(home, name), LOG_TAIL);
            logcat(out);
            for (String d : CRASH_DIRS) crashReports(out, new File(home, d));
            mipados(c, out, home);
        }
        return zip;
    }

    /**
     * MipadOS: iPadOS's processes as they are now (each is a Linux process running ikernel,
     * named after its program): pid, name, state, where the kernel holds it, CPU time. With
     * `dump`, each is sent ikernel's dump signal (kDumpSignal, SIGPWR: every guest thread's pc
     * and frames go into ikernel.log; a process stops for a moment), and the log is given time.
     * A boot that stops says which program it waits in.
     */
    static String processes(boolean dump) {
        StringBuilder b = new StringBuilder("pid name state wchan utime+stime(ticks) rss(MiB) threads\n");
        java.util.List<Integer> pids = Kernel.ikernelPids();
        for (int pid : pids) {
            String stat = first(new File("/proc/" + pid + "/stat"));
            String state = "?", cpu = "?";
            int close = stat.lastIndexOf(')');
            if (close > 0) {
                String[] f = stat.substring(close + 2).split(" ");
                if (f.length > 13) {
                    state = f[0];
                    try { cpu = String.valueOf(Long.parseLong(f[11]) + Long.parseLong(f[12])); }
                    catch (NumberFormatException x) { /* as read */ }
                }
            }
            b.append(pid).append(' ').append(first(new File("/proc/" + pid + "/comm")).trim()).append(' ')
                    .append(state).append(' ').append(first(new File("/proc/" + pid + "/wchan")).trim())
                    .append(' ').append(cpu).append(' ').append(rss(pid)).append(' ')
                    .append(threads(pid)).append('\n');
            // Each thread: its name, state and where the kernel holds it (wchan), and the
            // system call it is in (syscall: number, then arguments; "running" outside one).
            String[] tasks = new File("/proc/" + pid + "/task").list();
            if (tasks != null) {
                for (String t : tasks) {
                    String ts = first(new File("/proc/" + pid + "/task/" + t + "/stat"));
                    int c2 = ts.lastIndexOf(')');
                    String tstate = c2 > 0 && ts.length() > c2 + 2 ? ts.substring(c2 + 2, c2 + 3) : "?";
                    b.append("    task ").append(t).append(' ')
                            .append(first(new File("/proc/" + pid + "/task/" + t + "/comm")).trim()).append(' ')
                            .append(tstate).append(' ')
                            .append(first(new File("/proc/" + pid + "/task/" + t + "/wchan")).trim()).append(" syscall ")
                            .append(first(new File("/proc/" + pid + "/task/" + t + "/syscall")).trim()).append('\n');
                }
            }
        }
        b.append(pids.size()).append(" processes\n");
        if (dump && !pids.isEmpty()) {
            for (int pid : pids) {
                try { android.system.Os.kill(pid, 30); } catch (android.system.ErrnoException x) { /* gone */ }
            }
            android.os.SystemClock.sleep(5000);
            b.append("dump signal sent to each: their threads are in ikernel.log\n");
        }
        return b.toString();
    }

    private static String rss(int pid) {
        String[] f = first(new File("/proc/" + pid + "/statm")).split(" ");
        try {
            return String.valueOf(Long.parseLong(f[1]) * 4096 / (1024 * 1024));
        } catch (RuntimeException e) {
            return "?";
        }
    }

    private static String threads(int pid) {
        String[] t = new File("/proc/" + pid + "/task").list();
        return t != null ? String.valueOf(t.length) : "?";
    }

    private static String first(File f) {
        try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(f))) {
            String line = r.readLine();
            return line != null ? line : "";
        } catch (IOException e) {
            return "";
        }
    }

    /**
     * MipadOS's part of the archive: the host probe (run now if it never was), the processor and
     * the kernel as /proc says, the screen and the panel iPadOS is given (with its turn), and
     * the files of the GPU's check and of the identity iPadOS answers with. All text, no
     * firmware: what someone helping needs to see why the kernel, the GPU, the screen or
     * touch did what they did, without ADB.
     */
    private static void mipados(Context c, ZipOutputStream out, File home) throws IOException {
        File probe = HostProbe.report(c);
        if (!probe.exists()) HostProbe.run(c);
        tail(out, "mipados/host-probe.txt", probe, LOG_TAIL);
        tail(out, "mipados/cpuinfo.txt", new File("/proc/cpuinfo"), 1L << 20);
        tail(out, "mipados/kernel-version.txt", new File("/proc/version"), 1L << 16);
        tail(out, "mipados/meminfo.txt", new File("/proc/meminfo"), 1L << 16);
        StringBuilder d = new StringBuilder();
        android.util.DisplayMetrics m = c.getResources().getDisplayMetrics();
        android.graphics.Point real = PanelTurn.naturalSize(c);
        int[] panel = PanelChoice.panel(c, home);
        d.append("screen (natural orientation) ").append(real.x).append(" x ").append(real.y)
                .append(", rotation now ").append(PanelTurn.displayRotation(c))
                .append(", density ").append(m.density).append(", dpi ").append(m.xdpi).append(" x ").append(m.ydpi).append('\n');
        d.append("panel given to iPadOS ").append(panel[0]).append(" x ").append(panel[1]).append(" at ").append(panel[2])
                .append(" ppi (").append(PanelChoice.mode(c, home)).append("), on the glass turned ")
                .append(PanelTurn.onGlass(c, panel[0], panel[1])).append(" quarter(s), in the window now ")
                .append(PanelTurn.inView(c, panel[0], panel[1])).append('\n');
        d.append("device ").append(Device.current(c)).append(", sdk ").append(android.os.Build.VERSION.SDK_INT)
                .append(", ").append(android.os.Build.MANUFACTURER).append(' ').append(android.os.Build.MODEL)
                .append(" (").append(android.os.Build.DEVICE).append("), soc ")
                .append(android.os.Build.VERSION.SDK_INT >= 31 ? android.os.Build.SOC_MODEL : "?").append('\n');
        text(out, "mipados/display.txt", d.toString());
        tail(out, "mipados/identity.txt", new File(home, "root/System/Library/Caches/idroid/identity"), 1L << 16);
        tail(out, "mipados/display-override.txt", new File(home, "root/System/Library/Caches/idroid/display"), 1L << 16);
        tail(out, "mipados/gpu-driver.txt", new File(home, "gpu-driver"), 1L << 16);
    }

    /** The share sheet, for an archive collect made. */
    static void share(Activity a, File zip) {
        android.net.Uri uri = LogProvider.uri(zip);
        Intent send = new Intent(Intent.ACTION_SEND)
                .setType("application/zip")
                .putExtra(Intent.EXTRA_STREAM, uri)
                .putExtra(Intent.EXTRA_SUBJECT, zip.getName())
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        send.setClipData(ClipData.newRawUri(zip.getName(), uri));  // the grant reaches the chooser's pick
        Intent chooser = Intent.createChooser(send, a.getString(R.string.settings_logs));
        // Not to iOS: InstallActivity takes ZIP files too.
        chooser.putExtra(Intent.EXTRA_EXCLUDE_COMPONENTS,
                new android.content.ComponentName[] {new android.content.ComponentName(a, InstallActivity.class)});
        a.startActivity(chooser);
    }

    /** What files/ holds, one level down: which debugging files are there, how big things are. */
    private static String listing(File home) {
        StringBuilder s = new StringBuilder("files/:\n");
        File[] files = home.listFiles();
        if (files == null) return s.append("  (cannot list)\n").toString();
        Arrays.sort(files);
        for (File f : files)
            s.append("  ").append(f.getName()).append(f.isDirectory() ? "/" : "  " + f.length() + " bytes").append('\n');
        return s.toString();
    }

    private static void text(ZipOutputStream out, String name, String text) throws IOException {
        out.putNextEntry(new ZipEntry(name));
        out.write(text.getBytes("UTF-8"));
        out.closeEntry();
    }

    /** A file's last bytes, with a line that says what was left out. */
    private static void tail(ZipOutputStream out, String name, File f, long max) throws IOException {
        if (!f.isFile()) return;
        try (RandomAccessFile r = new RandomAccessFile(f, "r")) {
            long len = r.length(), from = Math.max(0, len - max);
            out.putNextEntry(new ZipEntry(name));
            if (from > 0) out.write(("[the first " + from + " of " + len + " bytes are left out]\n").getBytes("UTF-8"));
            r.seek(from);
            if (from > 0) while (r.getFilePointer() < len && r.read() != '\n') { }  // from a line's start
            byte[] buf = new byte[64 << 10];
            for (int n; (n = r.read(buf)) > 0; ) out.write(buf, 0, n);
            out.closeEntry();
        } catch (IOException e) {
            out.closeEntry();  // (one unreadable file does not spoil the rest)
        }
    }

    /** This app's own log lines (an app reads no one else's), the last LOGCAT_TAIL bytes of them. */
    private static void logcat(ZipOutputStream out) throws IOException {
        Process p;
        try {
            p = new ProcessBuilder("logcat", "-d", "-v", "threadtime").redirectErrorStream(true).start();
        } catch (IOException e) {
            text(out, "logcat.txt", "logcat did not start: " + e + "\n");
            return;
        }
        // Read it all, keeping the end: a ring of LOGCAT_TAIL bytes.
        byte[] ring = new byte[(int) LOGCAT_TAIL];
        long total = 0;
        try (InputStream in = p.getInputStream()) {
            byte[] buf = new byte[64 << 10];
            for (int n; (n = in.read(buf)) > 0; total += n)
                for (int i = 0; i < n; ) {
                    int at = (int) ((total + i) % ring.length), k = Math.min(n - i, ring.length - at);
                    System.arraycopy(buf, i, ring, at, k);
                    i += k;
                }
        } finally {
            p.destroy();
        }
        out.putNextEntry(new ZipEntry("logcat.txt"));
        if (total <= ring.length) out.write(ring, 0, (int) total);
        else {
            int at = (int) (total % ring.length);
            out.write(ring, at, ring.length - at);
            out.write(ring, 0, at);
        }
        out.closeEntry();
    }

    /** The newest of iOS's crash reports in a directory. */
    private static void crashReports(ZipOutputStream out, File dir) throws IOException {
        File[] files = dir.listFiles(File::isFile);
        if (files == null || files.length == 0) return;
        Arrays.sort(files, (x, y) -> Long.compare(y.lastModified(), x.lastModified()));
        String prefix = "crash/" + dir.getParentFile().getParentFile().getParentFile().getName() + "/";  // mobile/, root/
        for (int i = 0; i < Math.min(files.length, CRASH_REPORTS); i++)
            tail(out, prefix + files[i].getName(), files[i], CRASH_TAIL);
    }
}
