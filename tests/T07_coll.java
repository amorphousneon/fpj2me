import java.util.*;
public class T07_coll {
    public static void main(String[] args) {
        Vector v = new Vector();
        for (int i = 0; i < 25; i++) v.addElement(new Integer(i * i));
        v.removeElementAt(3); v.insertElementAt("ins", 0); v.setElementAt("set", 5);
        System.out.println(v.size() + " " + v.firstElement() + " " + v.lastElement() + " " + v.indexOf("set") + " " + v.contains(new Integer(16)));
        Enumeration e = v.elements(); int n = 0; while (e.hasMoreElements()) { Object o = e.nextElement(); if (o instanceof Integer) n += ((Integer) o).intValue(); }
        System.out.println(n);
        System.out.println(v);
        Hashtable h = new Hashtable();
        for (int i = 0; i < 40; i++) h.put("key" + i, new Integer(i));
        h.remove("key7"); h.put("key3", "three");
        System.out.println(h.size() + " " + h.get("key3") + " " + h.get("key7") + " " + h.get("key39") + " " + h.containsKey("key0"));
        Enumeration ks = h.keys(); StringBuffer sb = new StringBuffer(); int c = 0;
        while (ks.hasMoreElements() && c++ < 40) sb.append(ks.nextElement()).append(' ');
        System.out.println(sb);
        Enumeration es = h.elements(); long sum = 0;
        while (es.hasMoreElements()) { Object o = es.nextElement(); if (o instanceof Integer) sum += ((Integer) o).intValue(); }
        System.out.println(sum);
        Stack st = new Stack(); st.push("a"); st.push("b"); st.push("c");
        System.out.println(st.pop() + " " + st.peek() + " " + st.size() + " " + st.empty() + " " + st.search("a"));
        try { new Stack().pop(); } catch (EmptyStackException ex) { System.out.println("ESE"); }
        Random r = new Random(42);
        System.out.println(r.nextInt() + " " + r.nextInt(100) + " " + r.nextInt(64) + " " + r.nextLong() + " " + r.nextBoolean() + " " + r.nextDouble());
        Random r2 = new Random(7); int[] hist = new int[5]; for (int i = 0; i < 1000; i++) hist[r2.nextInt(5)]++;
        for (int i = 0; i < 5; i++) System.out.print(hist[i] + " "); System.out.println();
        try { v.elementAt(100); } catch (ArrayIndexOutOfBoundsException ex) { System.out.println(ex.getMessage()); }
        Hashtable ht2 = new Hashtable(); ht2.put(new Integer(1), "one"); ht2.put(new Integer(2), "two"); ht2.put(new Integer(12), "twelve");
        Enumeration k2 = ht2.keys(); while (k2.hasMoreElements()) System.out.print(k2.nextElement() + " "); System.out.println();
    }
}
