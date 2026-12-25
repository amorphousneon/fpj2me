package javax.microedition.io;
import java.io.*;

/** Raw SC6531E vendor-class USB bulk pipe (VID 1782 / PID 4d00, EP OUT 0x02 / EP IN 0x83). */
final class UsbConnection implements StreamConnection {
    private static native int usbInit();
    private static native int usbRead(byte[] b, int off, int len);
    private static native int usbWrite(byte[] b, int off, int len);
    private static native int usbAvailable();
    private static native void usbAbort();

    private volatile boolean closed;
    private UsbIn in;
    private UsbOut out;

    UsbConnection() throws ConnectionNotFoundException {
        if (usbInit() != 0) throw new ConnectionNotFoundException("comm:usb init failed");
    }

    public InputStream openInputStream() throws IOException {
        if (closed) throw new IOException("closed");
        if (in == null) in = new UsbIn();
        return in;
    }
    public DataInputStream openDataInputStream() throws IOException { return new DataInputStream(openInputStream()); }
    public OutputStream openOutputStream() throws IOException {
        if (closed) throw new IOException("closed");
        if (out == null) out = new UsbOut();
        return out;
    }
    public DataOutputStream openDataOutputStream() throws IOException { return new DataOutputStream(openOutputStream()); }
    public void close() throws IOException {
        closed = true;
        usbAbort();
        if (in != null) in.close();
        if (out != null) out.close();
    }

    static final class UsbIn extends InputStream {
        private volatile boolean c;
        private final byte[] one = new byte[1];
        public int read() throws IOException {
            if (c) return -1;
            int n = read(one, 0, 1);
            return n <= 0 ? -1 : (one[0] & 0xff);
        }
        public int read(byte[] b, int off, int len) throws IOException {
            if (b == null) throw new NullPointerException();
            if (off < 0 || len < 0 || len > b.length - off) throw new IndexOutOfBoundsException();
            if (len == 0) return 0;
            if (c) return -1;
            return usbRead(b, off, len);
        }
        public int available() throws IOException { return c ? 0 : usbAvailable(); }
        public void close() throws IOException { c = true; usbAbort(); }
    }

    static final class UsbOut extends OutputStream {
        private volatile boolean c;
        private final byte[] one = new byte[1];
        public void write(int b) throws IOException {
            if (c) throw new IOException("closed");
            one[0] = (byte) b;
            write(one, 0, 1);
        }
        public void write(byte[] b, int off, int len) throws IOException {
            if (b == null) throw new NullPointerException();
            if (off < 0 || len < 0 || len > b.length - off) throw new IndexOutOfBoundsException();
            if (c) throw new IOException("closed");
            if (len == 0) return;
            if (usbWrite(b, off, len) < 0) throw new IOException("usb write failed");
        }
        public void close() throws IOException { c = true; }
    }
}
