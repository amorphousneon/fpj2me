public class T09_misc {
    static final int K = 10;
    static final String PRE = "pre";
    static int[] data = { 5, 4, 3 };
    interface Visitor { void visit(int x); }
    class Inner { int get() { return base * 2; } }
    int base = 21;
    static class Gen { Object v; Gen(Object v) { this.v = v; } }
    static int sw(int x) { switch (x) { case 1: return 10; case 2: return 20; case 3: return 30; case 100: return 1000; case 200: return 2000; default: return -1; } }
    static long ltest(long a, long b) { return (a ^ b) + (a & b) - (a | b) + (a << 3) + (b >> 2) + (a >>> 1); }
    static int vsum(int[] xs) { int s = 0; for (int x : xs) s += x; return s; }
    static String describe(Object o) { if (o instanceof String) return "S:" + o; if (o instanceof Integer) return "I:" + o; if (o instanceof int[]) return "A:" + ((int[]) o).length; return "?"; }
    public static void main(String[] args) {
        System.out.println(K + PRE + data.length);
        T09_misc t = new T09_misc();
        Inner in = t.new Inner();
        System.out.println(in.get());
        final int[] acc = new int[1];
        Visitor v = new Visitor() { public void visit(int x) { acc[0] += x; } };
        for (int i = 1; i <= 10; i++) v.visit(i);
        System.out.println(acc[0]);
        for (int i : new int[] { 0, 1, 2, 3, 4, 100, 200, 201 }) System.out.print(sw(i) + " "); System.out.println();
        System.out.println(ltest(123456789L, 987654321L) + " " + ltest(-5L, 3L));
        System.out.println(vsum(new int[] { 1, 2, 3, 4 }));
        System.out.println(describe("x") + describe(new Integer(3)) + describe(new int[7]) + describe(new Object()));
        int x = 0; x += 5; x -= 2; x *= 4; x /= 3; x %= 3; x <<= 4; x >>= 1; x |= 1; x &= 0xff; x ^= 0x0f; System.out.println(x);
        char c = 'a'; c++; c += 2; System.out.println(c + " " + (c + 1) + " " + (char) (c + 1));
        short sh = 10; sh *= 1000; sh *= 10; System.out.println(sh);
        int i = 5; int j = i++ + ++i; System.out.println(i + " " + j);
        long big = Integer.MAX_VALUE; big++; System.out.println(big + " " + (int) big);
        System.out.println(1 + 2 + "s" + 1 + 2);
        String tern = i > 3 ? "big" : "small"; System.out.println(tern);
        Gen g = new Gen("boxed"); System.out.println(g.v);
        System.out.println(Integer.valueOf(77) + " " + Boolean.TRUE + " " + Character.valueOf('c'));
        System.out.println(t.getClass().getName() + " " + in.getClass().getName());
        Object o = t; System.out.println(o.equals(t) + " " + (o.hashCode() == t.hashCode()));
        System.out.println(System.currentTimeMillis() > 0);
        int[] counts = new int[3]; for (int n = 0; n < 30; n++) counts[n % 3]++; System.out.println(counts[0] + counts[1] + counts[2]);
        StringBuffer sb = new StringBuffer(); for (char ch = 'a'; ch <= 'e'; ch++) sb.append(ch); System.out.println(sb);
        System.out.println(Runtime.getRuntime().totalMemory() > 0);
    }
}
