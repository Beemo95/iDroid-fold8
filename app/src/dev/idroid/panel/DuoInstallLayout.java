// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.UUID;

/** An install is published as one directory, never as a partly moved root/disk pair. */
final class DuoInstallLayout {
    private static final String STATUS = "SYSTEM_CRYPTEX_REGISTRY_DATA_DIRS_PREPARED: not bootable; disk formatting/runtime pending\n";
    private static final String FORMAT = "newfs_apfs exited successfully; NXSB header checked; boot unverified\n";
    private static final long DISK_SIZE = 128L << 30;
    private static final LinkOption NOFOLLOW = LinkOption.NOFOLLOW_LINKS;

    private DuoInstallLayout() { }

    static File home(File base) {
        File active = new File(base, "active");
        return Files.isDirectory(active.toPath(), NOFOLLOW) ? active : base;
    }

    static File stage(File base) {
        return new File(base, "install-" + UUID.randomUUID());
    }

    private static boolean exact(Path p, String expected) throws IOException {
        byte[] bytes = expected.getBytes(StandardCharsets.UTF_8);
        return Files.isRegularFile(p, NOFOLLOW) && Files.size(p) == bytes.length
                && java.util.Arrays.equals(Files.readAllBytes(p), bytes);
    }

    static boolean ready(File dir) {
        Path p = dir.toPath(), root = p.resolve("root"), disks = p.resolve("disks");
        try {
            if (!Files.isDirectory(p, NOFOLLOW) || !Files.isDirectory(root, NOFOLLOW)
                    || !Files.isDirectory(disks, NOFOLLOW)
                    || !Files.isRegularFile(root.resolve("sbin/launchd"), NOFOLLOW)
                    || !exact(p.resolve("duo-status.txt"), STATUS)
                    || !exact(disks.resolve("duo-format-ready"), FORMAT)) return false;
            Path identity = root.resolve("System/Library/Caches/idroid/identity");
            if (!Files.isRegularFile(identity, NOFOLLOW) || Files.size(identity) > 4096) return false;
            java.util.List<String> lines = Files.readAllLines(identity, StandardCharsets.UTF_8);
            for (String expected : new String[]{"machine=iPhone19,4", "board=V68AP", "os_version=27.2.1", "os_build=24B91034"}) {
                String key = expected.substring(0, expected.indexOf('=') + 1);
                if (lines.stream().filter(x -> x.startsWith(key)).count() != 1 || !lines.contains(expected)) return false;
            }
            Path disk = disks.resolve("disk0s1");
            if (!Files.isRegularFile(disk, NOFOLLOW) || Files.size(disk) != DISK_SIZE) return false;
            byte[] header = new byte[48];
            try (RandomAccessFile f = new RandomAccessFile(disk.toFile(), "r")) { f.readFully(header); }
            ByteBuffer b = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN);
            long blockSize = Integer.toUnsignedLong(b.getInt(36)), blocks = b.getLong(40);
            return b.getInt(32) == 0x4253584e && blockSize >= 4096 && blockSize <= 65536
                    && (blockSize & (blockSize - 1)) == 0 && blocks > 0 && blocks <= DISK_SIZE / blockSize;
        } catch (IOException | RuntimeException e) {
            return false;
        }
    }

    // Caller serializes installs. Never replace a prior installation or symlink.
    static void publish(File base, File stage) throws IOException {
        Path dst = new File(base, "active").toPath();
        if (!stage.getCanonicalFile().getParentFile().equals(base.getCanonicalFile()) || !ready(stage))
            throw new IOException("Duo installation incomplete");
        if (Files.exists(dst, NOFOLLOW)) throw new IOException("Duo active installation already exists");
        Files.move(stage.toPath(), dst, StandardCopyOption.ATOMIC_MOVE);
    }
}
