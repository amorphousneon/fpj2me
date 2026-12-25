package java.io;
public class DataInputStream extends InputStream implements DataInput {
    private InputStream in;
    public DataInputStream(InputStream in) { this.in = in; }
    public int read() throws IOException { return in.read(); }
    public int read(byte[] b) throws IOException { return in.read(b, 0, b.length); }
    public int read(byte[] b, int off, int len) throws IOException { return in.read(b, off, len); }
    public long skip(long n) throws IOException { return in.skip(n); }
    public int available() throws IOException { return in.available(); }
    public void close() throws IOException { in.close(); }
    public void mark(int l) { in.mark(l); }
    public void reset() throws IOException { in.reset(); }
    public boolean markSupported() { return in.markSupported(); }
    public final void readFully(byte[] b) throws IOException { readFully(b, 0, b.length); }
    public final void readFully(byte[] b, int off, int len) throws IOException {
        if (len < 0) throw new IndexOutOfBoundsException();
        int n = 0;
        while (n < len) {
            int c = in.read(b, off + n, len - n);
            if (c < 0) throw new EOFException();
            n += c;
        }
    }
    public final int skipBytes(int n) throws IOException {
        int k = 0;
        while (k < n) { int c = (int) in.skip(n - k); if (c <= 0) break; k += c; }
        return k;
    }
    private int rd() throws IOException { int c = in.read(); if (c < 0) throw new EOFException(); return c; }
    public final boolean readBoolean() throws IOException { return rd() != 0; }
    public final byte readByte() throws IOException { return (byte) rd(); }
    public final int readUnsignedByte() throws IOException { return rd(); }
    public final short readShort() throws IOException { int a = rd(); int b = rd(); return (short) ((a << 8) | b); }
    public final int readUnsignedShort() throws IOException { int a = rd(); int b = rd(); return (a << 8) | b; }
    public final char readChar() throws IOException { int a = rd(); int b = rd(); return (char) ((a << 8) | b); }
    public final int readInt() throws IOException { int a = rd(), b = rd(), c = rd(), d = rd(); return (a << 24) | (b << 16) | (c << 8) | d; }
    public final long readLong() throws IOException { long hi = readInt(); long lo = readInt() & 0xffffffffL; return (hi << 32) | lo; }
    public final float readFloat() throws IOException { return Float.intBitsToFloat(readInt()); }
    public final double readDouble() throws IOException { return Double.longBitsToDouble(readLong()); }
    public final String readUTF() throws IOException { return readUTF(this); }
    public static final String readUTF(DataInput di) throws IOException {
        int len = di.readUnsignedShort();
        byte[] b = new byte[len];
        di.readFully(b, 0, len);
        char[] c = new char[len];
        int n = 0, i = 0;
        while (i < len) {
            int a = b[i++] & 0xff;
            if (a < 0x80) c[n++] = (char) a;
            else if ((a >> 5) == 6) {
                if (i >= len) throw new UTFDataFormatException();
                c[n++] = (char) (((a & 0x1f) << 6) | (b[i++] & 0x3f));
            } else if ((a >> 4) == 14) {
                if (i + 1 >= len) throw new UTFDataFormatException();
                int b1 = b[i++], b2 = b[i++];
                c[n++] = (char) (((a & 0x0f) << 12) | ((b1 & 0x3f) << 6) | (b2 & 0x3f));
            } else throw new UTFDataFormatException();
        }
        return new String(c, 0, n);
    }
}
