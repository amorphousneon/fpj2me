package java.lang;
public final class Byte extends Number {
    public static final byte MIN_VALUE = -128;
    public static final byte MAX_VALUE = 127;
    private final byte value;
    public Byte(byte b) { value = b; }
    public static Byte valueOf(byte b) { return new Byte(b); }
    public static Byte valueOf(String s) { return new Byte(parseByte(s)); }
    public static Byte valueOf(String s, int radix) { return new Byte(parseByte(s, radix)); }
    public int intValue() { return value; }
    public long longValue() { return value; }
    public float floatValue() { return value; }
    public double doubleValue() { return value; }
    public byte byteValue() { return value; }
    public int hashCode() { return value; }
    public boolean equals(Object o) { return o instanceof Byte && ((Byte) o).value == value; }
    public String toString() { return Integer.toString(value); }
    public static byte parseByte(String s) throws NumberFormatException { return parseByte(s, 10); }
    public static byte parseByte(String s, int radix) throws NumberFormatException { int v = Integer.parseInt(s, radix); if (v < -128 || v > 127) throw new NumberFormatException(); return (byte) v; }
}
