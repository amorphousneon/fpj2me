public class T01_basic {
    static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
    static long fact(int n) { long r = 1; for (int i = 2; i <= n; i++) r *= i; return r; }
    static int gcd(int a, int b) { return b == 0 ? a : gcd(b, a % b); }
    public static void main(String[] args) {
        System.out.println("Hello, fpjvm!");
        System.out.println(fib(20));
        System.out.println(fact(20));
        System.out.println(gcd(1071, 462));
        int sum = 0;
        for (int i = 0; i < 1000; i++) sum += i * i % 7;
        System.out.println(sum);
        long big = 1L << 40;
        System.out.println(big + " " + (big >> 3) + " " + (big >>> 35) + " " + (-big >>> 60));
        int x = Integer.MAX_VALUE; x++;
        System.out.println(x);
        System.out.println(7 / 2 + " " + (-7) / 2 + " " + 7 % 3 + " " + (-7) % 3);
        System.out.println((byte) 200 + " " + (short) 70000 + " " + (char) 65 + " " + (int) 'z');
        System.out.println(5 & 3 | 8 ^ 2);
        boolean b = 3 > 2 && 2 > 1 || false;
        System.out.println(b);
        long a = 123456789012L, c = 987654321L;
        System.out.println(a * c + " " + a / c + " " + a % c + " " + (a - c));
        System.out.println(Long.MAX_VALUE + " " + Long.MIN_VALUE);
        System.out.println(Integer.MIN_VALUE / -1);
        int[] t = new int[10];
        for (int i = 0; i < t.length; i++) t[i] = i * 3;
        int s2 = 0; for (int v : t) s2 += v;
        System.out.println(s2);
        outer:
        for (int i = 0; i < 5; i++) { for (int j = 0; j < 5; j++) { if (i * j == 6) { System.out.println("found " + i + "," + j); break outer; } } }
        int k = 0; do { k += 3; } while (k < 20);
        System.out.println(k);
        switch (k) { case 1: System.out.println("one"); break; case 21: System.out.println("twentyone"); break; default: System.out.println("other"); }
        switch (k % 1000) { case 5: case 100: System.out.println("x"); break; case 21: System.out.println("lookup21"); break; default: System.out.println("d"); }
    }
}
