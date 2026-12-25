package java.lang;
public final class Long extends Number {
    public static final long MIN_VALUE = 0x8000000000000000L;
    public static final long MAX_VALUE = 0x7fffffffffffffffL;
    private final long value;
    public Long(long v) { value = v; }
    public static Long valueOf(long l) { return new Long(l); }
    public static Long valueOf(String s) { return new Long(parseLong(s)); }
    public static Long valueOf(String s, int radix) { return new Long(parseLong(s, radix)); }
    public int intValue() { return (int) value; }
    public long longValue() { return value; }
    public float floatValue() { return value; }
    public double doubleValue() { return value; }
    public int hashCode() { return (int) (value ^ (value >>> 32)); }
    public boolean equals(Object o) { return o instanceof Long && ((Long) o).value == value; }
    public String toString() { return toString(value); }
    public static String toString(long l) { return toString(l, 10); }
    public static String toString(long l, int radix) {
        if (radix < 2 || radix > 36) radix = 10;
        if (l == 0) return "0";
        char[] buf = new char[65];
        int pos = 65;
        boolean neg = l < 0;
        if (!neg) l = -l;
        while (l != 0) { buf[--pos] = Character.forDigit((int) -(l % radix), radix); l /= radix; }
        if (neg) buf[--pos] = '-';
        return new String(buf, pos, 65 - pos);
    }
    public static String toHexString(long l) {
        if (l == 0) return "0";
        char[] buf = new char[16]; int pos = 16;
        while (l != 0) { buf[--pos] = Character.forDigit((int) (l & 15), 16); l >>>= 4; }
        return new String(buf, pos, 16 - pos);
    }
    public static long parseLong(String s) throws NumberFormatException { return parseLong(s, 10); }
    public static long parseLong(String s, int radix) throws NumberFormatException {
        if (s == null) throw new NumberFormatException("Cannot parse null string: null");
        if (radix < 2 || radix > 36) throw new NumberFormatException("radix " + radix);
        int len = s.length(), i = 0; boolean neg = false;
        if (len == 0) throw new NumberFormatException("For input string: \"\"");
        char first = s.charAt(0);
        if (first == '-' || first == '+') { neg = first == '-'; i = 1; if (len == 1) throw new NumberFormatException("For input string: \"" + s + "\""); }
        long limit = neg ? MIN_VALUE : -MAX_VALUE;
        long multmin = limit / radix, result = 0;
        while (i < len) {
            int d = Character.digit(s.charAt(i++), radix);
            if (d < 0 || result < multmin) throw new NumberFormatException("For input string: \"" + s + "\"");
            result *= radix;
            if (result < limit + d) throw new NumberFormatException("For input string: \"" + s + "\"");
            result -= d;
        }
        return neg ? result : -result;
    }
}
