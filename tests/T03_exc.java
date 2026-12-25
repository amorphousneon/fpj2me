public class T03_exc {
    static class MyEx extends Exception { int code; MyEx(String m, int c) { super(m); code = c; } }
    static int depth(int n) throws MyEx { if (n == 0) throw new MyEx("bottom", 42); return depth(n - 1) + 1; }
    static int fin() { try { return 1; } finally { System.out.println("finally in fin"); } }
    static int fin2() { int x = 1; try { throw new RuntimeException("r"); } catch (RuntimeException e) { x = 2; return x; } finally { x = 3; System.out.println("fin2 finally " + x); } }
    static void thrower(int kind) {
        int[] a = new int[3]; Object o = null; String s = "x";
        switch (kind) {
            case 0: a[5] = 1; break;
            case 1: o.toString(); break;
            case 2: System.out.println(1 / (kind - 2)); break;
            case 3: a = new int[-1]; break;
            case 4: o = "str"; Integer i = (Integer) o; break;
            case 5: System.out.println(s.charAt(9)); break;
            case 6: Integer.parseInt("12x"); break;
            case 7: throw new IllegalStateException("custom");
            case 8: a[-1] = 0; break;
            case 9: System.out.println(5L % (long) (kind - 9)); break;
        }
    }
    public static void main(String[] args) {
        try { depth(5); } catch (MyEx e) { System.out.println(e.getMessage() + " " + e.code); }
        System.out.println(fin());
        System.out.println(fin2());
        for (int k = 0; k < 10; k++) {
            try { thrower(k); System.out.println("no exception " + k); }
            catch (ArrayIndexOutOfBoundsException e) { System.out.println("AIOOBE " + e.getMessage()); }
            catch (NullPointerException e) { System.out.println("NPE"); }
            catch (ArithmeticException e) { System.out.println("AE " + e.getMessage()); }
            catch (NegativeArraySizeException e) { System.out.println("NASE"); }
            catch (ClassCastException e) { System.out.println("CCE"); }
            catch (IndexOutOfBoundsException e) { System.out.println("IOOBE"); }
            catch (NumberFormatException e) { System.out.println("NFE " + e.getMessage()); }
            catch (RuntimeException e) { System.out.println("RTE " + e); }
        }
        try { try { throw new Error("inner"); } finally { System.out.println("cleanup"); } } catch (Error e) { System.out.println("caught " + e.getMessage()); }
        try { Object[] big = new Object[3]; big[3] = null; } catch (Exception e) { System.out.println(e.getClass().getName()); }
        try { throw new MyEx("m", 1); } catch (Exception e) { System.out.println(e instanceof MyEx); }
        System.out.println("done");
    }
}
