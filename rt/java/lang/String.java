package java.lang;
public final class String {
    char[] value;
    int count;
    int hash;

    public String() { value = new char[0]; }
    public String(StringBuffer sb) { this(sb.toString()); }
    public String(String s) { value = new char[s.count]; count = s.count; System.arraycopy(s.value, 0, value, 0, count); }
    public String(char[] c) { this(c, 0, c.length); }
    public String(char[] c, int off, int len) {
        if (off < 0 || len < 0 || off > c.length - len) throw new StringIndexOutOfBoundsException();
        value = new char[len]; count = len; System.arraycopy(c, off, value, 0, len);
    }
    public String(byte[] b) { this(b, 0, b.length); }
    public String(byte[] b, int off, int len) {
        if (b == null) throw new NullPointerException();
        if (off < 0 || len < 0 || len > b.length - off) throw new StringIndexOutOfBoundsException();
        char[] tmp = new char[len]; int n = 0; int end = off + len;
        for (int i = off; i < end; ) {
            int c = b[i++] & 0xff;
            if (c < 0x80) tmp[n++] = (char) c;
            else if ((c & 0xe0) == 0xc0 && i < end) {
                int c2 = b[i++] & 0xff;
                if ((c2 & 0xc0) == 0x80) tmp[n++] = (char) (((c & 0x1f) << 6) | (c2 & 0x3f));
                else tmp[n++] = '?';
            } else if ((c & 0xf0) == 0xe0) {
                if (i + 1 < end) {
                    int c2 = b[i++] & 0xff, c3 = b[i++] & 0xff;
                    if ((c2 & 0xc0) == 0x80 && (c3 & 0xc0) == 0x80)
                        tmp[n++] = (char) (((c & 0x0f) << 12) | ((c2 & 0x3f) << 6) | (c3 & 0x3f));
                    else tmp[n++] = '?';
                } else {
                    while (i < end && (b[i] & 0xc0) == 0x80) i++;
                    tmp[n++] = '?';
                }
            } else if ((c & 0xf8) == 0xf0) {
                int rem = 3;
                while (rem-- > 0 && i < end && (b[i] & 0xc0) == 0x80) i++;
                tmp[n++] = '?';
            } else tmp[n++] = '?';
        }
        value = new char[n]; count = n; System.arraycopy(tmp, 0, value, 0, n);
    }
    public String(byte[] b, String enc) throws java.io.UnsupportedEncodingException { this(b, 0, b.length, enc); }
    public String(byte[] b, int off, int len, String enc) throws java.io.UnsupportedEncodingException {
        if (b == null || enc == null) throw new NullPointerException();
        if (off < 0 || len < 0 || len > b.length - off) throw new StringIndexOutOfBoundsException();
        String e = enc.toUpperCase();
        if (e.equals("UTF-8") || e.equals("UTF8")) { String t = new String(b, off, len); value = t.value; count = t.count; return; }
        if (e.equals("ISO-8859-1") || e.equals("ISO8859_1") || e.equals("US-ASCII") || e.equals("ASCII") || e.equals("CP1252") || e.equals("WINDOWS-1252")) {
            value = new char[len]; count = len; for (int i = 0; i < len; i++) value[i] = (char) (b[off + i] & 0xff); return;
        }
        if (e.equals("UTF-16BE") || e.equals("UTF-16")) { int n = len / 2; value = new char[n]; count = n; for (int i = 0; i < n; i++) value[i] = (char) (((b[off + 2 * i] & 0xff) << 8) | (b[off + 2 * i + 1] & 0xff)); return; }
        if (e.equals("UTF-16LE")) { int n = len / 2; value = new char[n]; count = n; for (int i = 0; i < n; i++) value[i] = (char) (((b[off + 2 * i + 1] & 0xff) << 8) | (b[off + 2 * i] & 0xff)); return; }
        throw new java.io.UnsupportedEncodingException(enc);
    }
    public byte[] getBytes(String enc) throws java.io.UnsupportedEncodingException {
        if (enc == null) throw new NullPointerException();
        String e = enc.toUpperCase();
        if (e.equals("UTF-8") || e.equals("UTF8")) return getBytes();
        if (e.equals("ISO-8859-1") || e.equals("ISO8859_1") || e.equals("US-ASCII") || e.equals("ASCII") || e.equals("CP1252") || e.equals("WINDOWS-1252")) {
            byte[] r = new byte[count]; for (int i = 0; i < count; i++) { char c = value[i]; r[i] = (byte) (c < 256 ? c : '?'); } return r;
        }
        if (e.equals("UTF-16BE") || e.equals("UTF-16")) { byte[] r = new byte[count * 2]; for (int i = 0; i < count; i++) { r[2 * i] = (byte) (value[i] >> 8); r[2 * i + 1] = (byte) value[i]; } return r; }
        if (e.equals("UTF-16LE")) { byte[] r = new byte[count * 2]; for (int i = 0; i < count; i++) { r[2 * i + 1] = (byte) (value[i] >> 8); r[2 * i] = (byte) value[i]; } return r; }
        throw new java.io.UnsupportedEncodingException(enc);
    }
    String(char[] v, int n, boolean share) { value = v; count = n; }

    public int length() { return count; }
    public boolean isEmpty() { return count == 0; }
    public char charAt(int i) {
        if (i < 0 || i >= count) throw new StringIndexOutOfBoundsException("index " + i + ", length " + count);
        return value[i];
    }
    public boolean equals(Object o) {
        if (this == o) return true;
        if (!(o instanceof String)) return false;
        String s = (String) o;
        if (s.count != count) return false;
        for (int i = 0; i < count; i++) if (value[i] != s.value[i]) return false;
        return true;
    }
    public boolean equalsIgnoreCase(String s) {
        if (s == null || s.count != count) return false;
        for (int i = 0; i < count; i++) {
            char a = value[i], b = s.value[i];
            if (a != b && Character.toUpperCase(a) != Character.toUpperCase(b) && Character.toLowerCase(a) != Character.toLowerCase(b)) return false;
        }
        return true;
    }
    public int hashCode() {
        int h = hash;
        if (h == 0 && count > 0) { for (int i = 0; i < count; i++) h = 31 * h + value[i]; hash = h; }
        return h;
    }
    public int compareTo(String s) {
        int n = count < s.count ? count : s.count;
        for (int i = 0; i < n; i++) { int d = value[i] - s.value[i]; if (d != 0) return d; }
        return count - s.count;
    }
    public int indexOf(int ch) { return indexOf(ch, 0); }
    public int indexOf(int ch, int from) {
        if (from < 0) from = 0;
        for (int i = from; i < count; i++) if (value[i] == ch) return i;
        return -1;
    }
    public int lastIndexOf(int ch) { return lastIndexOf(ch, count - 1); }
    public int lastIndexOf(int ch, int from) {
        if (from >= count) from = count - 1;
        for (int i = from; i >= 0; i--) if (value[i] == ch) return i;
        return -1;
    }
    public int indexOf(String s) { return indexOf(s, 0); }
    public int indexOf(String s, int from) {
        int n = s.count;
        if (from >= count) return n == 0 ? count : -1;
        if (from < 0) from = 0;
        if (n == 0) return from;
        for (int i = from; i <= count - n; i++) {
            int j = 0;
            while (j < n && value[i + j] == s.value[j]) j++;
            if (j == n) return i;
        }
        return -1;
    }
    public int lastIndexOf(String s) {
        int n = s.count;
        for (int i = count - n; i >= 0; i--) {
            int j = 0;
            while (j < n && value[i + j] == s.value[j]) j++;
            if (j == n) return i;
        }
        return -1;
    }
    public boolean contains(String s) { return indexOf(s) >= 0; }
    public boolean startsWith(String p) { return startsWith(p, 0); }
    public boolean startsWith(String p, int off) {
        if (off < 0 || off > count - p.count) return false;
        for (int i = 0; i < p.count; i++) if (value[off + i] != p.value[i]) return false;
        return true;
    }
    public boolean endsWith(String s) { return startsWith(s, count - s.count); }
    public String substring(int b) { return substring(b, count); }
    public String substring(int b, int e) {
        if (b < 0 || e > count || b > e) throw new StringIndexOutOfBoundsException("begin " + b + ", end " + e + ", length " + count);
        if (b == 0 && e == count) return this;
        char[] v = new char[e - b];
        System.arraycopy(value, b, v, 0, e - b);
        return new String(v, e - b, true);
    }
    public String concat(String s) {
        if (s.count == 0) return this;
        char[] v = new char[count + s.count];
        System.arraycopy(value, 0, v, 0, count);
        System.arraycopy(s.value, 0, v, count, s.count);
        return new String(v, v.length, true);
    }
    public String replace(char a, char b) {
        char[] v = null;
        for (int i = 0; i < count; i++)
            if (value[i] == a) { if (v == null) { v = new char[count]; System.arraycopy(value, 0, v, 0, count); } v[i] = b; }
        return v == null ? this : new String(v, count, true);
    }
    public String trim() {
        int s = 0, e = count;
        while (s < e && value[s] <= ' ') s++;
        while (e > s && value[e - 1] <= ' ') e--;
        return substring(s, e);
    }
    public String toLowerCase() {
        char[] v = null;
        for (int i = 0; i < count; i++) {
            char c = Character.toLowerCase(value[i]);
            if (c != value[i]) { if (v == null) { v = new char[count]; System.arraycopy(value, 0, v, 0, count); } v[i] = c; }
        }
        return v == null ? this : new String(v, count, true);
    }
    public String toUpperCase() {
        char[] v = null;
        for (int i = 0; i < count; i++) {
            char c = Character.toUpperCase(value[i]);
            if (c != value[i]) { if (v == null) { v = new char[count]; System.arraycopy(value, 0, v, 0, count); } v[i] = c; }
        }
        return v == null ? this : new String(v, count, true);
    }
    public char[] toCharArray() { char[] v = new char[count]; System.arraycopy(value, 0, v, 0, count); return v; }
    public void getChars(int sb, int se, char[] dst, int db) {
        if (sb < 0 || se > count || sb > se) throw new StringIndexOutOfBoundsException();
        System.arraycopy(value, sb, dst, db, se - sb);
    }
    public byte[] getBytes() {
        int n = 0;
        for (int i = 0; i < count; i++) { char c = value[i]; n += c < 0x80 ? 1 : c < 0x800 ? 2 : 3; }
        byte[] b = new byte[n]; int o = 0;
        for (int i = 0; i < count; i++) {
            char c = value[i];
            if (c < 0x80) b[o++] = (byte) c;
            else if (c < 0x800) { b[o++] = (byte) (0xc0 | c >> 6); b[o++] = (byte) (0x80 | (c & 0x3f)); }
            else { b[o++] = (byte) (0xe0 | c >> 12); b[o++] = (byte) (0x80 | (c >> 6 & 0x3f)); b[o++] = (byte) (0x80 | (c & 0x3f)); }
        }
        return b;
    }
    public native String intern();
    public String toString() { return this; }

    public static String valueOf(Object o) { return o == null ? "null" : o.toString(); }
    public static String valueOf(char[] c) { return new String(c); }
    public static String valueOf(boolean b) { return b ? "true" : "false"; }
    public static String valueOf(char c) { char[] v = new char[1]; v[0] = c; return new String(v, 1, true); }
    public static String valueOf(int i) { return Integer.toString(i); }
    public static String valueOf(long l) { return Long.toString(l); }
    public static String valueOf(float f) { return Float.toString(f); }
    public static String valueOf(double d) { return Double.toString(d); }
}
