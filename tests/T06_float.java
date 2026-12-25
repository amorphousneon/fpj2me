public class T06_float {
    public static void main(String[] args) {
        double[] ds = { 0.0, -0.0, 1.0, 0.1, 1.0 / 3, 2.0 / 3, 100.0, 123456789.0, 1e7, 9999999.0, 1.5e-5, 0.001, 0.0001, 1e10, 1.7976931348623157e308, 4.9e-324, 3.141592653589793, 2.718281828459045, 1e21, 123456.789e3 };
        for (int i = 0; i < ds.length; i++) System.out.println(ds[i]);
        float[] fs = { 0f, 1f, 0.1f, 1f / 3, 3.14159f, 1e10f, 1.5e-5f, 16777216f, 123456.789f, 3.4028235e38f };
        for (int i = 0; i < fs.length; i++) System.out.println(fs[i]);
        System.out.println(Math.sqrt(2) + " " + Math.abs(-2.5) + " " + Math.floor(-1.5) + " " + Math.ceil(-1.5) + " " + Math.round(2.5) + " " + Math.round(-2.5) + " " + Math.round(2.4f));
        System.out.println(Math.max(1.5, 2.5) + " " + Math.min(-0.0, 0.0) + " " + Math.pow(2, 10) + " " + Math.sin(0) + " " + Math.cos(0));
        double nan = 0.0 / 0.0, inf = 1.0 / 0.0;
        System.out.println(nan + " " + inf + " " + (-inf) + " " + (nan == nan) + " " + (nan != nan) + " " + (inf > 1e308));
        System.out.println((int) 3.99 + " " + (int) -3.99 + " " + (int) 1e20 + " " + (long) 1e30 + " " + (int) nan + " " + (long) -inf);
        System.out.println((float) 1.1 + " " + (double) 1.1f + " " + (int) 'a' * 1.5);
        float f = 0; for (int i = 0; i < 10; i++) f += 0.1f; System.out.println(f);
        double d = 0; for (int i = 0; i < 10; i++) d += 0.1; System.out.println(d);
        System.out.println(7.5 % 2 + " " + -7.5 % 2 + " " + 5.0f / 3);
        System.out.println(Double.parseDouble("3.25") + Double.parseDouble(" 1e3 ") + " " + Float.parseFloat("2.5"));
        System.out.println(Double.doubleToLongBits(1.0) + " " + Float.floatToIntBits(1.0f) + " " + Double.longBitsToDouble(4611686018427387904L) + " " + Float.intBitsToFloat(1078530011));
        System.out.println(1.0f == 1.0 ? "eq" : "ne");
        long l = 1L << 53; System.out.println((double) l + " " + (float) l + " " + (double) Long.MAX_VALUE);
        System.out.println(Double.valueOf(2.5).intValue() + " " + new Float(1.5f).doubleValue());
        try { Double.parseDouble("abc"); } catch (NumberFormatException e) { System.out.println("NFE"); }
    }
}
