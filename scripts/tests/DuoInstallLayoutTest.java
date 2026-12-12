// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.Path;

public final class DuoInstallLayoutTest {
    private static void require(boolean ok) { if (!ok) throw new AssertionError(); }
    private static void write(Path p, String s) throws IOException {
        Files.createDirectories(p.getParent());
        Files.writeString(p, s);
    }
    private static void failPublish(File base, File stage) throws IOException {
        try { DuoInstallLayout.publish(base, stage); throw new AssertionError("published invalid root"); }
        catch (IOException expected) { require(stage.exists()); }
    }
    public static void main(String[] args) throws Exception {
        Path base = Files.createTempDirectory("duo-layout-");
        try {
            File dir = base.toFile(), stage = DuoInstallLayout.stage(dir);
            require(DuoInstallLayout.home(dir).equals(dir) && !stage.exists());
            Path p = stage.toPath();
            write(p.resolve("root/sbin/launchd"), "fixture");
            require(!DuoInstallLayout.ready(stage));
            failPublish(dir, stage);
            write(p.resolve("duo-status.txt"), "SYSTEM_CRYPTEX_REGISTRY_DATA_DIRS_PREPARED: not bootable; disk formatting/runtime pending\n");
            write(p.resolve("root/System/Library/Caches/idroid/identity"), "machine=iPhone19,4\nboard=V68AP\nos_version=27.2.1\nos_build=24B91034\n");
            require(DuoInstallLayout.resumable(dir).equals(stage));
            File other = DuoInstallLayout.stage(dir);
            write(other.toPath().resolve("root/fixture"), "partial");
            require(DuoInstallLayout.resumable(dir).equals(stage));
            write(p.resolve("duo-operation.lock"), "lock");
            require(DuoInstallLayout.resumable(dir) == null);
            Files.delete(p.resolve("duo-operation.lock"));
            Files.createDirectories(p.resolve("disks"));
            try (RandomAccessFile f = new RandomAccessFile(p.resolve("disks/disk0s1").toFile(), "rw")) {
                f.setLength(128L << 30);
                byte[] h = new byte[48];
                ByteBuffer.wrap(h).order(ByteOrder.LITTLE_ENDIAN).putInt(32, 0x4253584e).putInt(36, 4096).putLong(40, (128L << 30)/4096);
                f.write(h);
            }
            require(!DuoInstallLayout.ready(stage));
            require(DuoInstallLayout.resumable(dir).equals(stage));
            write(p.resolve("disks/duo-format-ready"), "newfs_apfs exited successfully; NXSB header checked; boot unverified\n");
            require(DuoInstallLayout.ready(stage));
            require(DuoInstallLayout.resumable(dir) == null);
            Path identity = p.resolve("root/System/Library/Caches/idroid/identity");
            String old = Files.readString(identity);
            Files.writeString(identity, old + "machine=iPhone14,7\n");
            require(!DuoInstallLayout.ready(stage));
            Files.writeString(identity, old);
            DuoInstallLayout.publish(dir, stage);
            require(!stage.exists() && DuoInstallLayout.ready(DuoInstallLayout.home(dir)));
            File extra = DuoInstallLayout.stage(dir); require(extra.mkdir());
            failPublish(dir, extra);
            require(DuoInstallLayout.ready(DuoInstallLayout.home(dir)));
            System.out.println("DuoInstallLayoutTest PASS");
        } finally {
            try (java.util.stream.Stream<Path> paths = Files.walk(base)) {
                for (Path p : (Iterable<Path>) paths.sorted(java.util.Comparator.reverseOrder())::iterator) Files.delete(p);
            }
        }
    }
}
