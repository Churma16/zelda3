package com.churma.zelda3;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

final class RomCheck {
    private static final String kUsRomSha256 = "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
    private static final long kRomSize = 1024 * 1024;

    private RomCheck() {
    }

    static String check(File file) {
        if (!file.isFile()) return "No ROM file.";
        long size = file.length();
        long skip = (size & 0xfffff) == 0x200 ? 0x200 : 0;
        long dataSize = size - skip;
        if (dataSize != kRomSize)
            return "The ROM must be the 1 MiB US release; this file has " + dataSize + " bytes of ROM data.";
        try (InputStream in = new FileInputStream(file)) {
            skipFully(in, skip);
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            byte[] buffer = new byte[64 * 1024];
            int read;
            while ((read = in.read(buffer)) > 0)
                digest.update(buffer, 0, read);
            String hash = hex(digest.digest());
            if (!kUsRomSha256.equals(hash))
                return "This is not the US release. SHA-256:\n" + hash;
            return null;
        } catch (IOException | NoSuchAlgorithmException e) {
            return "Could not read the ROM: " + e.getMessage();
        }
    }

    private static void skipFully(InputStream in, long count) throws IOException {
        long left = count;
        while (left > 0) {
            long skipped = in.skip(left);
            if (skipped <= 0) {
                if (in.read() < 0) throw new IOException("unexpected end of file");
                skipped = 1;
            }
            left -= skipped;
        }
    }

    private static String hex(byte[] bytes) {
        StringBuilder text = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) text.append(String.format("%02x", b & 0xff));
        return text.toString();
    }
}
