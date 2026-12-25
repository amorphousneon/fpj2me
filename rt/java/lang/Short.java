package java.lang;
public final class Short extends Number {
    public static final short MIN_VALUE = -32768;
    public static final short MAX_VALUE = 32767;
    private final short value;
    public Short(short s) { value = s; }
    public static Short valueOf(short s) { return new Short(s); }
    public int intValue() { return value; }
    public long longValue() { return value; }
    public float floatValue() { return value; }
    public double doubleValue() { return value; }
    public short shortValue() { return value; }
    public int hashCode() { return value; }
    public boolean equals(Object o) { return o instanceof Short && ((Short) o).value == value; }
    public String toString() { return Integer.toString(value); }
}
