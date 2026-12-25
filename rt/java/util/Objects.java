package java.util;
public final class Objects {
    private Objects() {}
    public static Object requireNonNull(Object o) { if (o == null) throw new NullPointerException(); return o; }
    public static boolean equals(Object a, Object b) { return a == b || (a != null && a.equals(b)); }
}
