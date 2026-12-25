package java.lang;
public final class Integer extends Number {
    public static final int MIN_VALUE = 0x80000000;
    public static final int MAX_VALUE = 0x7fffffff;
    private final int value;
    public Integer(int v) { value = v; }
    public Integer(String s) throws NumberFormatException { value = parseInt(s); }
    public static Integer valueOf(int i) { return new Integer(i); }
    public static Integer valueOf(String s) { return new Integer(parseInt(s)); }
    public static Integer valueOf(String s, int radix) { return new Integer(parseInt(s, radix)); }
    public int intValue() { return value; }
    public long longValue() { return value; }
    public float floatValue() { return value; }
    public double doubleValue() { return value; }
    public int hashCode() { return value; }
    public boolean equals(Object o) { return o instanceof Integer && ((Integer) o).value == value; }
    public int compareTo(Integer o) { return value < o.value ? -1 : value == o.value ? 0 : 1; }
    public String toString() { return toString(value); }
    public static String toString(int i) { return toString(i, 10); }
    public static String toString(int i, int radix) {
        if (radix < 2 || radix > 36) radix = 10;
        if (i == 0) return "0";
        char[] buf = new char[33];
        int pos = 33;
        boolean neg = i < 0;
        if (!neg) i = -i;
        while (i != 0) { buf[--pos] = Character.forDigit(-(i % radix), radix); i /= radix; }
        if (neg) buf[--pos] = '-';
        return new String(buf, pos, 33 - pos);
    }
    private static String unsigned(int i, int shift) {
        char[] buf = new char[32];
        int pos = 32, mask = (1 << shift) - 1;
        do { buf[--pos] = Character.forDigit(i & mask, 1 << shift); i >>>= shift; } while (i != 0);
        return new String(buf, pos, 32 - pos);
    }
    public static String toHexString(int i) { return unsigned(i, 4); }
    public static String toOctalString(int i) { return unsigned(i, 3); }
    public static String toBinaryString(int i) { return unsigned(i, 1); }
    public static Integer decode(String s) throws NumberFormatException {
        if (s == null || s.length() == 0) throw bad(s, 10);
        int i = 0, radix = 10; boolean neg = false;
        char c = s.charAt(0);
        if (c == '-' || c == '+') { neg = c == '-'; i = 1; }
        if (i >= s.length()) throw bad(s, 10);
        if (s.startsWith("0x", i) || s.startsWith("0X", i)) { i += 2; radix = 16; }
        else if (s.startsWith("#", i)) { i += 1; radix = 16; }
        else if (s.charAt(i) == '0' && i + 1 < s.length()) { i += 1; radix = 8; }
        if (i >= s.length()) throw bad(s, radix);
        int v = parseInt(neg ? "-" + s.substring(i) : s.substring(i), radix);
        return valueOf(v);
    }
    public static Integer getInteger(String nm) { return getInteger(nm, null); }
    public static Integer getInteger(String nm, int val) { Integer r = getInteger(nm, null); return r != null ? r : valueOf(val); }
    public static Integer getInteger(String nm, Integer val) {
        if (nm == null || nm.length() == 0) return val;
        String v = System.getProperty(nm);
        if (v == null) return val;
        try { return decode(v); } catch (NumberFormatException e) { return val; }
    }
    public static int parseInt(String s) throws NumberFormatException { return parseInt(s, 10); }
    public static int parseInt(String s, int radix) throws NumberFormatException {
        if (s == null) throw new NumberFormatException("Cannot parse null string: null");
        if (radix < 2 || radix > 36) throw new NumberFormatException("radix " + radix + " out of range");
        int len = s.length();
        if (len == 0) throw new NumberFormatException("For input string: \"\"" + (radix != 10 ? " under radix " + radix : ""));
        int i = 0; boolean neg = false;
        char first = s.charAt(0);
        if (first == '-' || first == '+') { neg = first == '-'; i = 1; if (len == 1) throw bad(s, radix); }
        int limit = neg ? MIN_VALUE : -MAX_VALUE;
        int multmin = limit / radix, result = 0;
        while (i < len) {
            int d = Character.digit(s.charAt(i++), radix);
            if (d < 0 || result < multmin) throw bad(s, radix);
            result *= radix;
            if (result < limit + d) throw bad(s, radix);
            result -= d;
        }
        return neg ? result : -result;
    }
    private static NumberFormatException bad(String s, int radix) {
        return new NumberFormatException("For input string: \"" + s + "\"" + (radix != 10 ? " under radix " + radix : ""));
    }
}
