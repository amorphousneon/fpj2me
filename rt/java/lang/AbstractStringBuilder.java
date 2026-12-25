package java.lang;
abstract class AbstractStringBuilder {
    char[] value;
    int count;
    AbstractStringBuilder(int cap) { if (cap < 0) throw new NegativeArraySizeException(); value = new char[cap < 1 ? 1 : cap]; }
    void grow(int min) {
        if (min > value.length) {
            int n = value.length * 2 + 2;
            if (n < min) n = min;
            char[] v = new char[n];
            System.arraycopy(value, 0, v, 0, count);
            value = v;
        }
    }
    public int length() { return count; }
    public int capacity() { return value.length; }
    public void ensureCapacity(int c) { grow(c); }
    public char charAt(int i) { if (i < 0 || i >= count) throw new StringIndexOutOfBoundsException("index " + i + ",length " + count); return value[i]; }
    public void setCharAt(int i, char c) { if (i < 0 || i >= count) throw new StringIndexOutOfBoundsException("index " + i + ",length " + count); value[i] = c; }
    public void setLength(int n) {
        if (n < 0) throw new StringIndexOutOfBoundsException();
        grow(n);
        for (int i = count; i < n; i++) value[i] = 0;
        count = n;
    }
    void appendStr(String s) {
        if (s == null) s = "null";
        int n = s.length();
        grow(count + n);
        s.getChars(0, n, value, count);
        count += n;
    }
    void appendChar(char c) { grow(count + 1); value[count++] = c; }
    void appendChars(char[] c) { grow(count + c.length); System.arraycopy(c, 0, value, count, c.length); count += c.length; }
    void insertStr(int at, String s) {
        if (at < 0 || at > count) throw new StringIndexOutOfBoundsException("offset " + at + ", length " + count);
        if (s == null) s = "null";
        int n = s.length();
        grow(count + n);
        System.arraycopy(value, at, value, at + n, count - at);
        s.getChars(0, n, value, at);
        count += n;
    }
    void deleteRange(int s, int e) {
        if (e > count) e = count;
        if (s < 0 || s > e) throw new StringIndexOutOfBoundsException();
        System.arraycopy(value, e, value, s, count - e);
        count -= e - s;
    }
    void reverseChars() {
        for (int i = 0, j = count - 1; i < j; i++, j--) { char t = value[i]; value[i] = value[j]; value[j] = t; }
    }
    public String substring(int s) { return substring(s, count); }
    public String substring(int s, int e) {
        if (s < 0 || e > count || s > e) throw new StringIndexOutOfBoundsException();
        return new String(value, s, e - s);
    }
    public int indexOf(String s) { return toString().indexOf(s); }
    public String toString() { return new String(value, 0, count); }
}
