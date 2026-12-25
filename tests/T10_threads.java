public class T10_threads {
    static int counter;
    static final Object lock = new Object();
    static void inc() { synchronized (lock) { counter++; } }
    static int c2; static synchronized void inc2() { c2++; }
    static class Buffer {
        int[] items = new int[4]; int n, head;
        synchronized void put(int v) throws InterruptedException { while (n == items.length) wait(); items[(head + n) % 4] = v; n++; notifyAll(); }
        synchronized int take() throws InterruptedException { while (n == 0) wait(); int v = items[head]; head = (head + 1) % 4; n--; notifyAll(); return v; }
    }
    public static void main(String[] args) throws Exception {
        Thread[] ts = new Thread[4];
        for (int i = 0; i < 4; i++) {
            ts[i] = new Thread(new Runnable() { public void run() { for (int k = 0; k < 5000; k++) { inc(); inc(); inc2(); } } });
            ts[i].start();
        }
        for (int i = 0; i < 4; i++) ts[i].join();
        System.out.println("counter " + counter + " " + c2);

        final Buffer buf = new Buffer();
        Thread prod = new Thread() { public void run() { try { for (int i = 1; i <= 50; i++) buf.put(i); buf.put(-1); } catch (InterruptedException e) {} } };
        final long[] sum = new long[1];
        Thread cons = new Thread() { public void run() { try { int v; while ((v = buf.take()) != -1) sum[0] += v; } catch (InterruptedException e) {} } };
        prod.start(); cons.start(); prod.join(); cons.join();
        System.out.println("sum " + sum[0]);

        Thread a = new Thread("A") { public void run() { try { Thread.sleep(120); } catch (InterruptedException e) {} System.out.println("A woke"); } };
        Thread b = new Thread("B") { public void run() { try { Thread.sleep(40); } catch (InterruptedException e) {} System.out.println("B woke"); } };
        a.start(); b.start();
        System.out.println("started " + a.isAlive() + " " + b.getName());
        Thread.sleep(200);
        System.out.println("after sleep " + a.isAlive() + " " + b.isAlive());

        Thread sl = new Thread() { public void run() { try { Thread.sleep(5000); System.out.println("not interrupted"); } catch (InterruptedException e) { System.out.println("interrupted"); } } };
        sl.start(); Thread.sleep(30); sl.interrupt(); sl.join();

        Thread bad = new Thread() { public void run() { throw new RuntimeException("boom"); } };
        bad.start(); bad.join();
        System.out.println("main continues");
        System.out.println(Thread.currentThread().getName());
        try { a.start(); } catch (IllegalThreadStateException e) { System.out.println("ITSE"); }
        try { lock.notify(); } catch (IllegalMonitorStateException e) { System.out.println("IMSE"); }
        final long[] res = new long[2];
        Thread spin = new Thread() { public void run() { long x = 0; for (int i = 0; i < 3000000; i++) x += i; res[0] = x; } };
        Thread spin2 = new Thread() { public void run() { long x = 0; for (int i = 0; i < 3000000; i++) x -= i; res[1] = x; } };
        spin.start(); spin2.start(); spin.join(); spin2.join();
        System.out.println("spin " + res[0] + " " + res[1]);
        System.out.println("end");
    }
}
