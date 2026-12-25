package javax.bluetooth;
public class UUID { private String s; public UUID(long v) { s = Long.toString(v); } public UUID(String v, boolean sh) { s = v; } public String toString() { return s; } public boolean equals(Object o) { return o instanceof UUID && ((UUID) o).s.equals(s); } public int hashCode() { return s.hashCode(); } }
