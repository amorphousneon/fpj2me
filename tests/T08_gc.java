public class T08_gc {
    static class Node { int val; Node next; byte[] pad; Node(int v, Node n) { val = v; next = n; pad = new byte[40]; } }
    static Node keep;
    public static void main(String[] args) {
        long check = 0;
        for (int round = 0; round < 200; round++) {
            Node head = null;
            for (int i = 0; i < 200; i++) head = new Node(i, head);
            int s = 0; for (Node n = head; n != null; n = n.next) s += n.val;
            check += s;
            if (round % 50 == 0) keep = head;
            String tmp = ""; for (int i = 0; i < 20; i++) tmp += i;
            check += tmp.length();
            int[] garbage = new int[500]; garbage[round] = round; check += garbage[round];
        }
        int live = 0; for (Node n = keep; n != null; n = n.next) live++;
        System.out.println(check + " " + live);
        Object[] table = new Object[100];
        for (int i = 0; i < 30000; i++) { table[i % 100] = new int[10 + i % 50]; if (i % 7 == 0) table[(i * 3) % 100] = "s" + i; }
        int nonNull = 0; for (int i = 0; i < 100; i++) if (table[i] != null) nonNull++;
        System.out.println(nonNull);
        StringBuffer sb = new StringBuffer(); for (int i = 0; i < 2000; i++) sb.append(i % 10);
        System.out.println(sb.length());
        long[][] grid = new long[50][]; for (int i = 0; i < 50; i++) { grid[i] = new long[50]; for (int j = 0; j < 50; j++) grid[i][j] = (long) i * j; }
        long gs = 0; for (int i = 0; i < 50; i++) for (int j = 0; j < 50; j++) gs += grid[i][j]; System.out.println(gs);
        System.out.println("gc ok");
    }
}
