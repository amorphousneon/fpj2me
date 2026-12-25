package java.io;
public class InputStreamReader extends Reader {
    private InputStream in; private boolean utf8 = true; private int pend = -1;
    public InputStreamReader(InputStream is) { in = is; }
    public InputStreamReader(InputStream is, String enc) throws UnsupportedEncodingException {
        in = is;
        String e = enc == null ? "UTF-8" : enc.toUpperCase();
        if (e.equals("UTF-8") || e.equals("UTF8")) utf8 = true;
        else if (e.equals("ISO-8859-1") || e.equals("ISO8859_1") || e.equals("US-ASCII") || e.equals("ASCII")) utf8 = false;
        else throw new UnsupportedEncodingException(enc);
    }
    public int read() throws IOException {
        if (pend >= 0) { int c = pend; pend = -1; return c; }
        int b = in.read();
        if (b < 0 || !utf8 || b < 0x80) return b;
        if ((b & 0xe0) == 0xc0) {
            int b2 = in.read();
            if (b2 < 0 || (b2 & 0xc0) != 0x80) return '?';
            return ((b & 0x1f) << 6) | (b2 & 0x3f);
        }
        if ((b & 0xf0) == 0xe0) {
            int b2 = in.read(), b3 = in.read();
            if (b2 < 0 || b3 < 0 || (b2 & 0xc0) != 0x80 || (b3 & 0xc0) != 0x80) return '?';
            return ((b & 0x0f) << 12) | ((b2 & 0x3f) << 6) | (b3 & 0x3f);
        }
        if ((b & 0xf8) == 0xf0) {
            in.read(); in.read(); in.read();
            return '?';
        }
        return '?';
    }
    public int read(char[] c, int off, int len) throws IOException {
        if (c == null) throw new NullPointerException();
        if (off < 0 || len < 0 || len > c.length - off) throw new IndexOutOfBoundsException();
        if (len == 0) return 0;
        int n = 0;
        while (n < len) { int ch = read(); if (ch < 0) break; c[off + n++] = (char) ch; if (in.available() <= 0 && pend < 0) break; }
        return n == 0 ? -1 : n;
    }
    public boolean ready() throws IOException { return pend >= 0 || in.available() > 0; }
    public void close() throws IOException { in.close(); }
}
