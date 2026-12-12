// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.bxiidn.mipados;

import android.content.Context;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.net.InetSocketAddress;
import java.net.Socket;

/**
 * iOS on this device: ikernel (the native library libikernel.so of this package, an
 * executable) running the firmware in the app's data directory, launchd first. Its
 * processes are children of the app's process and share its identity and sandbox. So is
 * the GPU's host (Gpu), started before them where the device has a GPU for it.
 */
final class Kernel {
    private static final String TAG = "iDroid";
    private static final long PANEL_GONE_MS = 5000;  // for a killed system's panel link to close
    private static Process process;  // the first ikernel process (launchd), if this app process started it
    private static volatile int generation;  // one more for each boot, to tell a watcher its boot is gone
    private static final Object bootLock = new Object();  // a boot beginning and a watcher reporting do not cross

    enum State { NO_FIRMWARE, RUNNING, FAILED }

    private Kernel() { }

    /** The directory of the device the app is now (Device): files/ for the phone. */
    static File home(Context c) {
        return Device.current(c).home(c);
    }

    /** Is the firmware's root file system in place (scripts/demo.sh puts it there)? */
    static boolean hasFirmware(Context c) {
        return new File(home(c), "root/sbin/launchd").exists();
    }

    /** Boots iOS unless it is running already (from this or an earlier app process). */
    static synchronized State boot(Context c) {
        if (!hasFirmware(c)) return State.NO_FIRMWARE;
        if (process != null && process.isAlive()) return State.RUNNING;
        if (panelAnswers()) return State.RUNNING;
        synchronized (bootLock) {
            killAll();  // what is left of a boot that no longer serves the panel
            ++generation;  // a watcher of the last boot's end belongs to that one, not this
        }
        File home = home(c);
        HomeReady.forget(c);  // the new system says again when its Home Screen is up
        String ikernel = c.getApplicationInfo().nativeLibraryDir + "/libikernel.so";
        java.util.List<String> cmd = new java.util.ArrayList<>();
        cmd.add(ikernel);
        cmd.add("--root");
        cmd.add(new File(home, "root").getPath());
        cmd.add("--battery-socket");
        cmd.add(BatteryLink.socketPath(c).getPath());
        GuestFiles.install(c, new File(home, "root"));  // the speaker's driver, the app installer, an 8-bit framebuffer
        // Hardware rendering, where the GPU's host starts.
        boolean phone = Device.current(c).ios();  // an iPad draws as the phone does
        java.util.List<String> gpu = Gpu.start(c, home);
        cmd.addAll(gpu);
        if (phone && gpu.isEmpty()) {
            // Drawn on the CPU, going Home from an app can abort backboardd ("found !=
            // slist->end ()", push_surface, ogl-context.cpp, under
            // CA::OGL::AsynchronousNode::retain_surface), and SpringBoard starts again. It
            // depends on timing: a Pixel 6 whose shared cache traps on few PAC instructions
            // aborts every time, the same phone kept busy does not. Without Core Animation's
            // asynchronous layers the path is not taken. Like the GPU's options this is a
            // --guest-env: one of ikernel's 16, not given to the programs --only leaves out,
            // and replaced by a later one of the same name in ikernel.args.
            cmd.add("--guest-env");
            cmd.add("CA_DISABLE_ASYNCHRONOUS=1");
        }
        // MipadOS: every process's end and every kill in ikernel.log (--log proc: a line each),
        // so that a boot that does not reach the Home Screen says why in the diagnostic ZIP.
        cmd.add("--log");
        cmd.add("proc");
        // ... and two minutes in, and again at four, the process table and every guest thread's
        // stack (proc::start_dump_watch): a boot that stops says where, in the ZIP.
        cmd.add("--dump-after");
        cmd.add("120");
        cmd.addAll(lines(new File(home, "ikernel.args")));
        java.util.List<String> program = lines(new File(home, "ikernel.run"));
        if (program.isEmpty()) cmd.add("/sbin/launchd"); else cmd.addAll(program);
        // MipadOS: the last boot's log is kept beside this one's (ikernel.prev.log, in the
        // diagnostic ZIP), and the boot screen's minute-by-minute status starts again.
        File logFile = new File(home, "ikernel.log");
        if (logFile.length() > 0) logFile.renameTo(new File(home, "ikernel.prev.log"));
        new File(home, "boot-status.txt").delete();
        try {
            process = new ProcessBuilder(cmd)
                    .directory(home)
                    .redirectErrorStream(true)
                    .redirectOutput(new File(home, "ikernel.log"))
                    .start();
            Log.i(TAG, "booted: " + ikernel);
            return State.RUNNING;
        } catch (IOException e) {
            Log.e(TAG, "cannot start ikernel", e);
            return State.FAILED;
        }
    }

    /**
     * Whether the system now running is the one this app process started: boot did not find
     * one already (another app process's, which outlives this one's watching).
     */
    static boolean started() {
        return process != null;
    }

    /** The boot this is: a watcher reports only while its own is still the latest. */
    static int generation() {
        return generation;
    }

    /** Reports on a boot that ended, unless a later one has begun meanwhile. */
    static void report(int boot, Runnable report) {
        synchronized (bootLock) {  // a boot cannot begin between the check and the report
            if (boot == generation) report.run();
        }
    }

    /**
     * Whether the system this app process started has ended: its first process, the one that
     * runs launchd. False while it runs, and when this process did not start it (a system
     * booted earlier, by another app process, still runs: boot found its panel).
     */
    static boolean ended() {
        Process p = process;  // one read: a device switch clears the field meanwhile
        return p != null && !p.isAlive();
    }

    /**
     * The last word the log has on why a boot ended: the guest process that trapped or was
     * signalled (ikernel writes "guest breakpoint", or launchd "exits, status"), a panic, an
     * abort. Null when the end of the log says nothing of the kind. Only the end: a boot that
     * fails writes the reason last, and the log of a long run is large (64 KiB read).
     */
    static String why(Context c) {
        File log = new File(home(c), "ikernel.log");
        final int tail = 64 * 1024;
        try (java.io.RandomAccessFile f = new java.io.RandomAccessFile(log, "r")) {
            long from = Math.max(0, f.length() - tail);
            f.seek(from);
            byte[] b = new byte[(int) (f.length() - from)];
            f.readFully(b);
            String[] lines = new String(b, java.nio.charset.StandardCharsets.UTF_8).split("\n");
            String recent = null;
            for (int i = lines.length - 1; i >= 0; i--) {
                String line = lines[i].trim();
                if (line.isEmpty()) continue;
                if (!(line.contains("guest breakpoint") || line.contains("exits, status")
                        || line.contains("panic") || line.contains("abort")))
                    continue;
                // The system's own end is launchd's: a daemon that aborted and was started again
                // before it says nothing of why this boot stopped.
                if (line.contains("launchd") || line.contains("pid 1 "))
                    return shorten(line);
                if (recent == null) recent = line;
            }
            // Nothing of launchd's: the last failure in the log, and said to be just that.
            return recent == null ? null : shorten("last log: " + recent);
        } catch (IOException e) {
            Log.w(TAG, "cannot read the end of " + log, e);
        }
        return null;
    }

    /**
     * MipadOS: the last program the boot started, as --log proc says it ("proc: pid N (host H)
     * runs PATH (t+Ss)"): its path and time, or null.
     */
    static String lastStarted(Context c) {
        File log = new File(home(c), "ikernel.log");
        final int tail = 1024 * 1024;
        try (java.io.RandomAccessFile f = new java.io.RandomAccessFile(log, "r")) {
            long from = Math.max(0, f.length() - tail);
            f.seek(from);
            byte[] b = new byte[(int) (f.length() - from)];
            f.readFully(b);
            String[] lines = new String(b, java.nio.charset.StandardCharsets.UTF_8).split("\n");
            for (int i = lines.length - 1; i >= 0; i--) {
                int at = lines[i].indexOf(") runs ");
                if (lines[i].startsWith("proc: pid ") && at > 0) return lines[i].substring(at + 7).trim();
            }
        } catch (IOException e) {
            Log.w(TAG, "cannot read the end of " + log, e);
        }
        return null;
    }

    /** MipadOS: how many lines of the end of ikernel.log (its last 4 MB) contain `what`. */
    static int count(Context c, String what) {
        File log = new File(home(c), "ikernel.log");
        final int tail = 4 * 1024 * 1024;
        int n = 0;
        try (java.io.RandomAccessFile f = new java.io.RandomAccessFile(log, "r")) {
            long from = Math.max(0, f.length() - tail);
            f.seek(from);
            byte[] b = new byte[(int) (f.length() - from)];
            f.readFully(b);
            String text = new String(b, java.nio.charset.StandardCharsets.ISO_8859_1);
            for (int at = text.indexOf(what); at >= 0; at = text.indexOf(what, at + what.length())) ++n;
        } catch (IOException e) {
            Log.w(TAG, "cannot read the end of " + log, e);
        }
        return n;
    }

    private static String shorten(String line) {
        return line.length() > 200 ? line.substring(0, 200) : line;
    }

    /**
     * For debugging, two files beside the root, absent normally, one argument per line:
     * ikernel.args, options for ikernel (tracing and the like), and ikernel.run, a guest
     * program and its arguments to run instead of launchd (a test, in the app's sandbox).
     * (A third, gpu-host.args, is the GPU's host's: Gpu.)
     */
    static java.util.List<String> lines(File f) {
        java.util.List<String> args = new java.util.ArrayList<>();
        if (!f.exists()) return args;
        try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(f))) {
            for (String line; (line = r.readLine()) != null; )
                if (!line.trim().isEmpty()) args.add(line.trim());
        } catch (IOException e) {
            Log.w(TAG, "cannot read " + f, e);
        }
        return args;
    }

    /**
     * Makes the app another device: the one that runs is powered off and the choice is kept,
     * both under boot's lock, so a boot asked for meanwhile (an activity that came back while
     * the switch ran) waits and then starts the new device, never the old one again, and
     * never takes the old one's last moments for the new one running.
     */
    static synchronized void switchTo(Context c, Device d) {
        killAll();
        process = null;
        // The processes are ending, not ended: until the old system's panel link is gone a
        // boot would take it for a running system of the new device and start nothing.
        long deadline = android.os.SystemClock.uptimeMillis() + PANEL_GONE_MS;
        while (panelAnswers() && android.os.SystemClock.uptimeMillis() < deadline)
            android.os.SystemClock.sleep(50);
        Device.select(c, d);
    }

    /** Powers the phone off: ends every guest process. */
    static synchronized void shutdown() {
        killAll();
        process = null;
    }

    private static boolean panelAnswers() {
        try (Socket s = new Socket()) {
            s.connect(new InetSocketAddress("127.0.0.1", PanelLink.PORT), 300);
            return true;
        } catch (IOException e) {
            return false;
        }
    }

    /**
     * Every guest process is an ikernel process of this app (others are not visible in
     * /proc); the GPU's host and its helpers go with them.
     */
    /**
     * Ends what a boot left: iOS's processes at once, then the GPU's host with SIGTERM, which it
     * takes as a quiesce, writing its pipeline cache, so the next boot does not compile again what
     * this one did (seconds of stalls on a driver whose creates are slow). A host that has not
     * ended in HOST_EXIT_MS is killed. Not on the main thread: boot's callers run it on their own.
     */
    /**
     * MipadOS: the program a process of this app's runs, by its executable's path. On HyperOS
     * (the Xiaomi Pad 6) readlink of another process's /proc/PID/exe is refused even within the
     * app's own uid (0.2.0-alpha.3's diagnostic ZIP listed no process while the boot ran), so
     * where it is, the first word of /proc/PID/cmdline answers: ikernel's processes are forks of
     * the one the app started, and keep its argv[0], the library's path. Null: not readable.
     */
    static String program(int pid) {
        try {
            return Os.readlink("/proc/" + pid + "/exe");
        } catch (ErrnoException x) {
            // refused, or gone: the command line
        }
        try (java.io.FileInputStream in = new java.io.FileInputStream("/proc/" + pid + "/cmdline")) {
            byte[] b = new byte[4096];
            int n = in.read(b);
            if (n <= 0) return null;
            int end = 0;
            while (end < n && b[end] != 0) end++;
            return new String(b, 0, end, java.nio.charset.StandardCharsets.UTF_8);
        } catch (IOException x) {
            return null;
        }
    }

    /** MipadOS: the pids of iPadOS's processes (ikernel's), as program() finds them. */
    static java.util.List<Integer> ikernelPids() {
        java.util.List<Integer> pids = new java.util.ArrayList<>();
        File[] entries = new File("/proc").listFiles();
        if (entries == null) return pids;
        for (File e : entries) {
            int pid;
            try {
                pid = Integer.parseInt(e.getName());
            } catch (NumberFormatException x) {
                continue;
            }
            String exe = program(pid);
            if (exe != null && exe.endsWith("/libikernel.so")) pids.add(pid);
        }
        return pids;
    }

    private static void killAll() {
        File[] entries = new File("/proc").listFiles();
        if (entries == null) return;
        int self = android.os.Process.myPid();
        java.util.List<Integer> hosts = new java.util.ArrayList<>();
        for (File e : entries) {
            int pid;
            try {
                pid = Integer.parseInt(e.getName());
            } catch (NumberFormatException x) {
                continue;
            }
            if (pid == self) continue;
            String exe = program(pid);
            if (exe == null) continue;  // not ours, or gone
            if (exe.endsWith("/libikernel.so")) {
                android.os.Process.killProcess(pid);
            } else if (exe.endsWith("/" + Gpu.HOST)) {
                hosts.add(pid);
            } else {
                for (String program : Gpu.PROGRAMS)
                    if (exe.endsWith("/" + program)) android.os.Process.killProcess(pid);
            }
        }
        for (int pid : hosts) {
            try {
                Os.kill(pid, android.system.OsConstants.SIGTERM);
            } catch (ErrnoException x) {
                // gone
            }
        }
        long deadline = android.os.SystemClock.uptimeMillis() + HOST_EXIT_MS;
        for (int pid : hosts) {
            while (new File("/proc/" + pid).exists() && android.os.SystemClock.uptimeMillis() < deadline) {
                try {
                    Thread.sleep(50);
                } catch (InterruptedException x) {
                    Thread.currentThread().interrupt();
                    break;
                }
            }
            if (new File("/proc/" + pid).exists()) android.os.Process.killProcess(pid);
        }
    }

    /**
     * How long the GPU's host may take to write its caches and end (killAll): past its own quiesce
     * deadline (2.5 s, gpu-host.cpp's exit_on_sigterm), so that a quiesce that takes its whole
     * time still reaches the last write.
     */
    private static final long HOST_EXIT_MS = 3000;
}
