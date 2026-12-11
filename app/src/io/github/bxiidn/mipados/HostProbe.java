// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.bxiidn.mipados;

import android.content.Context;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.TimeUnit;

/**
 * MipadOS: the host probe (app/jni/hostprobe.c, libmipadosprobe.so) run as the app, what it found
 * kept in files/host-probe.txt for the diagnostic archive. The device check takes its verdict for
 * the kernel: what ikernel needs of it, tried, in place of its version number.
 */
final class HostProbe {
    private static final String TAG = "MipadOS";
    static final String LIB = "libmipadosprobe.so", REPORT = "host-probe.txt";

    enum Verdict { PASS, FAIL, NONE }

    static final class Result {
        final Verdict verdict;
        final String kernel;       // the release
        final String failed;       // the required checks that failed, or ""
        final List<String> lines;  // everything it printed

        Result(Verdict verdict, String kernel, String failed, List<String> lines) {
            this.verdict = verdict;
            this.kernel = kernel;
            this.failed = failed;
            this.lines = lines;
        }

        /** Checks that passed only by a fallback or were done without (INFO), for the guide. */
        String fallbacks() {
            StringBuilder b = new StringBuilder();
            for (String l : lines) {
                String[] w = l.split(" ", 4);
                if (w.length >= 3 && w[0].equals("CHECK") && w[2].equals("INFO"))
                    b.append(b.length() > 0 ? ", " : "").append(w[1]);
            }
            return b.toString();
        }
    }

    private HostProbe() { }

    static File report(Context c) {
        return new File(c.getFilesDir(), REPORT);
    }

    /** Runs the probe (seconds; not on the main thread) and keeps what it printed. */
    static Result run(Context c) {
        File exe = new File(c.getApplicationInfo().nativeLibraryDir, LIB);
        List<String> lines = new ArrayList<>();
        if (!exe.exists()) return new Result(Verdict.NONE, Setup.kernelRelease(), "", lines);
        String out;
        try {
            Process p = new ProcessBuilder(exe.getPath()).redirectErrorStream(true).start();
            ByteArrayOutputStream b = new ByteArrayOutputStream();
            try (InputStream in = p.getInputStream()) {
                byte[] buf = new byte[4096];
                for (int n; (n = in.read(buf)) > 0; ) b.write(buf, 0, n);
            }
            if (!p.waitFor(120, TimeUnit.SECONDS)) p.destroyForcibly();
            out = b.toString("UTF-8");
        } catch (IOException | InterruptedException e) {
            Log.w(TAG, "the host probe did not run", e);
            out = "ERROR " + e;
        }
        try {
            Files.write(report(c).toPath(), out.getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            Log.w(TAG, "cannot keep the host probe's report", e);
        }
        return parse(out);
    }

    static Result parse(String out) {
        List<String> lines = new ArrayList<>();
        Verdict v = Verdict.NONE;
        String kernel = Setup.kernelRelease(), failed = "";
        for (String l : out.split("\n")) {
            if (l.isEmpty()) continue;
            lines.add(l);
            if (l.startsWith("KERNEL ")) kernel = l.split(" ")[1];
            if (l.startsWith("VERDICT ")) {
                String[] w = l.split(" ");
                v = w.length > 1 && w[1].equals("PASS") ? Verdict.PASS : Verdict.FAIL;
                failed = w.length > 2 && !w[2].equals("-") ? w[2] : "";
            }
        }
        if (v == Verdict.NONE && !lines.isEmpty()) {
            v = Verdict.FAIL;  // it ended before its verdict: a crash, or a check that hung
            failed = "the probe stopped early";
        }
        return new Result(v, kernel, failed, lines);
    }
}
