package de.smartcaravan.cockpit;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

/**
 * Handy-Protokoll ueber Bluetooth (docs/HANDY-PROTOKOLL.md, Version 1) ohne jede Android-Klasse,
 * damit es sich am Rechner pruefen laesst.
 */
final class PhoneProto {
    static final int START = 0x80, END = 0x40;

    private PhoneProto() {
    }

    /** Schreibt einen Rahmen ans Display und kehrt erst zurueck, wenn er angenommen ist. */
    interface Writer {
        void write(byte[] frame) throws IOException;
    }

    static final class Reply {
        final int status;
        final String body;

        Reply(int status, String body) {
            this.status = status;
            this.body = body;
        }
    }

    /** Nutzbytes je Rahmen: 3 Byte ATT-Kopf und 2 Byte Rahmenkopf gehen von der MTU ab. */
    static int frameData(int mtu) {
        return Math.min(mtu > 3 ? mtu - 3 : 20, 244) - 2;
    }

    static List<byte[]> frames(int id, byte[] payload, int mtu) {
        int per = frameData(mtu);
        List<byte[]> out = new ArrayList<>();
        int pos = 0;
        do {
            int n = Math.min(per, payload.length - pos);
            byte[] frame = new byte[n + 2];
            frame[0] = (byte) ((pos == 0 ? START : 0) | (pos + n >= payload.length ? END : 0));
            frame[1] = (byte) id;
            System.arraycopy(payload, pos, frame, 2, n);
            out.add(frame);
            pos += n;
        } while (pos < payload.length);
        return out;
    }

    static byte[] request(String method, String path, String body) {
        String text = method + " " + path + (body == null || body.isEmpty() ? "" : "\n" + body);
        return text.getBytes(StandardCharsets.UTF_8);
    }

    /** Eine Anfrage nach der anderen; die Rahmen der Antwort kommen ueber {@link #received}. */
    static final class Session {
        private final Writer writer;
        private final LinkedBlockingQueue<byte[]> incoming = new LinkedBlockingQueue<>();
        private final long timeoutMs;
        volatile int mtu = 23;
        private volatile boolean closed;
        private int nextId = 1;

        Session(Writer writer, long timeoutMs) {
            this.writer = writer;
            this.timeoutMs = timeoutMs;
        }

        void received(byte[] frame) {
            incoming.add(frame);
        }

        /** Weckt eine wartende Anfrage, wenn die Verbindung weg ist. */
        void close() {
            closed = true;
            incoming.add(new byte[0]);
        }

        synchronized Reply call(String method, String path, String body) throws IOException {
            // 429 heisst: das Display bearbeitet gerade eine andere Anfrage.
            for (int attempt = 0; ; attempt++) {
                Reply reply = once(method, path, body);
                if (reply.status != 429 || !reply.body.contains("beschaeftigt") || attempt >= 10) return reply;
                pause(200);
            }
        }

        private Reply once(String method, String path, String body) throws IOException {
            if (closed) throw new IOException("Bluetooth-Verbindung getrennt");
            int id = nextId;
            nextId = nextId % 255 + 1;
            incoming.clear();
            for (byte[] frame : frames(id, request(method, path, body), mtu)) writer.write(frame);
            ByteArrayOutputStream data = null;
            long deadline = System.nanoTime() + TimeUnit.MILLISECONDS.toNanos(timeoutMs);
            while (true) {
                byte[] frame;
                try {
                    frame = incoming.poll(Math.max(0, deadline - System.nanoTime()), TimeUnit.NANOSECONDS);
                } catch (InterruptedException e) {
                    Thread.currentThread().interrupt();
                    throw new IOException("Abgebrochen");
                }
                if (closed) throw new IOException("Bluetooth-Verbindung getrennt");
                if (frame == null) throw new IOException("Das Display antwortet nicht");
                if (frame.length < 2 || (frame[1] & 0xFF) != id) continue;
                if ((frame[0] & START) != 0) data = new ByteArrayOutputStream();
                if (data == null) continue;
                data.write(frame, 2, frame.length - 2);
                if (data.size() > 24576 + 2) throw new IOException("Antwort zu groß");
                if ((frame[0] & END) == 0) continue;
                byte[] all = data.toByteArray();
                if (all.length < 2) throw new IOException("Antwort unlesbar");
                return new Reply((all[0] & 0xFF) << 8 | all[1] & 0xFF,
                        new String(all, 2, all.length - 2, StandardCharsets.UTF_8));
            }
        }

        private static void pause(long ms) throws IOException {
            try {
                Thread.sleep(ms);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                throw new IOException("Abgebrochen");
            }
        }
    }
}
