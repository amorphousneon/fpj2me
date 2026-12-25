public class T02_oop {
    interface Shape { double area(); String name(); }
    static abstract class Base implements Shape {
        static int count;
        protected String label;
        Base(String l) { label = l; count++; init(); }
        void init() { System.out.println("Base.init " + label); }
        public String name() { return label; }
        public String toString() { return name() + "[" + (int) area() + "]"; }
    }
    static class Rect extends Base {
        int w, h;
        Rect(int w, int h) { super("rect"); this.w = w; this.h = h; }
        void init() { System.out.println("Rect.init w=" + w); }
        public double area() { return w * h; }
    }
    static class Square extends Rect {
        Square(int s) { super(s, s); label = "square"; }
        public String name() { return "SQ:" + super.name(); }
    }
    static class Circle extends Base {
        int r;
        Circle(int r) { super("circle"); this.r = r; }
        public double area() { return 3 * r * r; }
    }
    static class Counter { private int n; void inc() { n++; } int get() { return n; } }
    static int sinit = initS();
    static int initS() { System.out.println("static init T02_oop"); return 5; }
    int inst = 7;
    { inst += 3; }
    public static void main(String[] args) {
        Shape[] shapes = { new Rect(3, 4), new Square(5), new Circle(2) };
        for (int i = 0; i < shapes.length; i++) System.out.println(shapes[i]);
        System.out.println(Base.count);
        Object o = shapes[1];
        System.out.println(o instanceof Rect);
        System.out.println(o instanceof Circle);
        System.out.println(o instanceof Shape);
        Rect r = (Rect) o;
        System.out.println(r.w + " " + r.name());
        try { Circle c = (Circle) o; System.out.println("no"); } catch (ClassCastException e) { System.out.println("CCE"); }
        Counter c = new Counter();
        for (int i = 0; i < 100; i++) c.inc();
        System.out.println(c.get());
        System.out.println(new T02_oop().inst);
        Object[] objs = new String[2];
        try { objs[0] = new Integer(1); } catch (ArrayStoreException e) { System.out.println("ASE"); }
        Runnable run = new Runnable() { public void run() { System.out.println("anon run " + sinit); } };
        run.run();
        System.out.println(new Object().equals(new Object()));
        String s = "abc";
        System.out.println(s.equals("abc") + " " + (s == "abc") + " " + s.hashCode());
    }
}
