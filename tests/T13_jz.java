public class T13_jz {
    int f;
    static int sum(int[] a, int n) { int s = 0; for (int i = 0; i < n; i++) s += a[i] * 3 + (s >> 2); return s; }
    static int oob(int[] a, int i) { try { return a[i] + 1; } catch (ArrayIndexOutOfBoundsException e) { return -1; } }
    static int nul(int[] a) { try { return a[0] + a.length; } catch (NullPointerException e) { return -2; } }
    static int nul2(int[] a) { try { int k = 3; k += 4; a[1] = k; return a[1]; } catch (NullPointerException e) { return -3; } }
    static int l0(int x) { x += 5; x = x * 2; x ^= 0x55; return x; }
    int inst(int k) { int t = 0; for (int i = 0; i < k; i++) { t += i; f += t & 7; } return t + f; }
    static int sw(int v) { switch (v) { case 1: return 10; case 2: return 20; case 7: return 70; default: return -1; } }
    static long lng(int n) { long s = 0; for (int i = 0; i < n; i++) s += i * 100000L; return s; }
    static float flt(float a) { float s = 0; for (int i = 0; i < 10; i++) s += a * i; return s; }
    static int bytes(byte[] b, char[] c, short[] sh) {
        int s = 0;
        for (int i = 0; i < b.length; i++) { b[i] = (byte) (i * 37); c[i] = (char) (i * 5000); sh[i] = (short) (i * 9000); }
        for (int i = 0; i < b.length; i++) s += b[i] + c[i] + sh[i];
        return s;
    }
    static int div(int a, int b) { try { return a / b; } catch (ArithmeticException e) { return -99; } }
    static int deep(int n) { return n <= 0 ? 0 : 1 + deep(n - 1); }
    static int shifts(int a) { return (a << 3) + (a >> 2) + (a >>> 28) + (a & 0xff) + (a | 3) + (a ^ 0x1234) + (-a) + (byte) a + (char) a + (short) a; }
    public static void main(String[] x) {
        int[] a = new int[100];
        for (int i = 0; i < a.length; i++) a[i] = i * 7 - 50;
        System.out.println(sum(a, 100));
        System.out.println(oob(a, 5) + " " + oob(a, 100) + " " + oob(a, -1));
        System.out.println(nul(null) + " " + nul(a) + " " + nul2(null) + " " + nul2(a));
        System.out.println(l0(10) + " " + l0(-3));
        T13_jz t = new T13_jz();
        System.out.println(t.inst(50) + " " + t.f);
        System.out.println(sw(1) + " " + sw(2) + " " + sw(7) + " " + sw(5));
        System.out.println(lng(1000));
        System.out.println(flt(1.5f));
        System.out.println(bytes(new byte[40], new char[40], new short[40]));
        System.out.println(div(7, 2) + " " + div(7, 0));
        System.out.println(deep(500));
        for (int i = -3; i < 3; i++) System.out.print(shifts(i * 123456789) + " ");
        System.out.println();
        int h = 0; for (int i = 0; i < 100000; i++) { h = h * 31 + i; if ((h & 1) == 0) h ^= i; }
        System.out.println(h);
    }
}
