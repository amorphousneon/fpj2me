public class T05_arrays {
    static void bubble(int[] a) { for (int i = 0; i < a.length; i++) for (int j = 0; j + 1 < a.length - i; j++) if (a[j] > a[j + 1]) { int t = a[j]; a[j] = a[j + 1]; a[j + 1] = t; } }
    static void quick(int[] a, int lo, int hi) {
        if (lo >= hi) return;
        int p = a[(lo + hi) / 2], i = lo, j = hi;
        while (i <= j) { while (a[i] < p) i++; while (a[j] > p) j--; if (i <= j) { int t = a[i]; a[i] = a[j]; a[j] = t; i++; j--; } }
        quick(a, lo, j); quick(a, i, hi);
    }
    public static void main(String[] args) {
        int[] a = new int[20]; long seed = 12345;
        for (int i = 0; i < a.length; i++) { seed = (seed * 1103515245L + 12345L) & 0x7fffffffL; a[i] = (int) (seed % 100); }
        int[] b = (int[]) a.clone(); int[] c = new int[a.length]; System.arraycopy(a, 0, c, 0, a.length);
        bubble(a); quick(b, 0, b.length - 1);
        boolean same = true; for (int i = 0; i < a.length; i++) if (a[i] != b[i]) same = false;
        System.out.print(same + ":"); for (int i = 0; i < a.length; i++) System.out.print(" " + a[i]); System.out.println();
        System.out.println(c[0] + " " + c[19]);
        boolean[] sieve = new boolean[100]; int primes = 0;
        for (int i = 2; i < 100; i++) { if (!sieve[i]) { primes++; for (int j = i * i; j < 100; j += i) sieve[j] = true; } }
        System.out.println(primes);
        int[][] m = new int[4][5];
        for (int i = 0; i < 4; i++) for (int j = 0; j < 5; j++) m[i][j] = i * j;
        int tot = 0; for (int[] row : m) for (int v : row) tot += v;
        System.out.println(tot + " " + m.length + " " + m[0].length);
        int[][][] cube = new int[2][3][4]; cube[1][2][3] = 9; System.out.println(cube[1][2][3] + cube[0][0][0]);
        int[][] jag = new int[3][]; jag[0] = new int[1]; jag[1] = new int[2]; System.out.println(jag[2] == null);
        long[] la = new long[3]; la[1] = 1L << 50; la[2] = -la[1]; System.out.println(la[0] + " " + la[1] + " " + la[2]);
        byte[] ba = new byte[3]; ba[0] = (byte) 200; ba[1] = 127; ba[1]++; System.out.println(ba[0] + " " + ba[1]);
        char[] ca = { 'a', 'b' }; ca[0] += 2; System.out.println(ca[0] + "" + ca[1]);
        short[] sa = new short[2]; sa[0] = (short) 40000; System.out.println(sa[0]);
        String[] names = { "x", "yy", "zzz" }; int len = 0; for (String n : names) len += n.length(); System.out.println(len);
        Object[] objs = new Object[2]; objs[0] = names; System.out.println(objs[0] == names);
        double[] da = new double[2]; da[0] = 1.5; da[1] = da[0] * 2; System.out.println(da[1]);
        float[] fa = new float[2]; fa[0] = 0.25f; System.out.println(fa[0] * 4);
        int[] big = new int[10000]; for (int i = 0; i < big.length; i++) big[i] = i; long s = 0; for (int v : big) s += v; System.out.println(s);
        int[] copy = new int[5]; System.arraycopy(a, 5, copy, 0, 5); System.out.println(copy[0] + " " + copy[4]);
        try { System.arraycopy(a, 0, copy, 0, 99); } catch (ArrayIndexOutOfBoundsException e) { System.out.println("aioobe"); }
        System.out.println(a.getClass().getName() + " " + names.getClass().getName() + " " + m.getClass().getName());
    }
}
