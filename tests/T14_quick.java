public class T14_quick {
    int v, w;
    static int get(T14_quick o) { try { return o.v + o.w; } catch (NullPointerException e) { return -1; } }
    static int put(T14_quick o, int k) { try { o.v = k; o.w = k * 2; return 1; } catch (NullPointerException e) { return -2; } }
    static int loop(T14_quick o, int n) { int s = 0; for (int i = 0; i < n; i++) { o.v += i; s += o.v ^ o.w; o.w = s & 255; } return s; }
    public static void main(String[] a) {
        T14_quick o = new T14_quick();
        int s = 0;
        for (int i = 0; i < 20; i++) { put(o, i); s += get(o); }
        System.out.println(s + " " + get(null) + " " + put(null, 5) + " " + get(o) + " " + put(o, 9));
        System.out.println(loop(o, 1000) + " " + o.v + " " + o.w);
        try { loop(null, 5); } catch (NullPointerException e) { System.out.println("npe"); }
        System.out.println(loop(o, 3));
    }
}
