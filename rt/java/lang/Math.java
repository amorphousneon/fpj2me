package java.lang;
public final class Math {
    public static final double E = 2.718281828459045;
    public static final double PI = 3.141592653589793;
    private Math() {}
    public static int abs(int a) { return a < 0 ? -a : a; }
    public static long abs(long a) { return a < 0 ? -a : a; }
    public static float abs(float a) { return a <= 0.0f ? 0.0f - a : a; }
    public static double abs(double a) { return a <= 0.0 ? 0.0 - a : a; }
    public static int max(int a, int b) { return a >= b ? a : b; }
    public static long max(long a, long b) { return a >= b ? a : b; }
    public static float max(float a, float b) {
        if (a != a) return a;
        if (b != b) return b;
        if (a == 0.0f && b == 0.0f) return Float.floatToIntBits(a) == 0 ? a : b;
        return a >= b ? a : b;
    }
    public static double max(double a, double b) {
        if (a != a) return a;
        if (b != b) return b;
        if (a == 0.0 && b == 0.0) return Double.doubleToLongBits(a) == 0L ? a : b;
        return a >= b ? a : b;
    }
    public static int min(int a, int b) { return a <= b ? a : b; }
    public static long min(long a, long b) { return a <= b ? a : b; }
    public static float min(float a, float b) {
        if (a != a) return a;
        if (b != b) return b;
        if (a == 0.0f && b == 0.0f) return Float.floatToIntBits(a) != 0 ? a : b;
        return a <= b ? a : b;
    }
    public static double min(double a, double b) {
        if (a != a) return a;
        if (b != b) return b;
        if (a == 0.0 && b == 0.0) return Double.doubleToLongBits(a) != 0L ? a : b;
        return a <= b ? a : b;
    }
    public static native double sqrt(double a);
    public static native double sin(double a);
    public static native double cos(double a);
    public static native double tan(double a);
    public static native double asin(double a);
    public static native double acos(double a);
    public static native double atan(double a);
    public static native double atan2(double y, double x);
    public static native double exp(double a);
    public static native double log(double a);
    public static native double pow(double a, double b);
    public static native double floor(double a);
    public static native double ceil(double a);
    public static int round(float a) {
        if (a != a) return 0;
        if (a == 0.49999997f) return 0;
        return (int) floor((double) a + 0.5);
    }
    public static long round(double a) {
        if (a != a) return 0L;
        if (a == 0.49999999999999994) return 0L;
        return (long) floor(a + 0.5);
    }
    public static double toRadians(double d) { return d / 180.0 * PI; }
    public static double toDegrees(double r) { return r * 180.0 / PI; }
    private static java.util.Random rnd;
    public static double random() { if (rnd == null) rnd = new java.util.Random(); return rnd.nextDouble(); }
}
