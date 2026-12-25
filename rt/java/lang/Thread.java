package java.lang;
public class Thread implements Runnable {
    public static final int MIN_PRIORITY = 1, NORM_PRIORITY = 5, MAX_PRIORITY = 10;
    private static int counter;
    private Runnable target;
    private String name;
    private int tid;
    private boolean daemon;
    private int priority = 5;
    public Thread() { this(null, null); }
    public Thread(Runnable r) { this(r, null); }
    public Thread(String n) { this(null, n); }
    public Thread(Runnable r, String n) { target = r; name = n != null ? n : "Thread-" + (counter++); }
    public void run() { if (target != null) target.run(); }
    public synchronized void start() { start0(); }
    private native void start0();
    public static native Thread currentThread();
    public static native void sleep(long ms) throws InterruptedException;
    public static native void yield();
    public static int activeCount() { return Thread.currentThread().isAlive() ? 1 : 0; }
    public final native boolean isAlive();
    public final native void join() throws InterruptedException;
    public void interrupt() { interrupt0(); }
    private native void interrupt0();
    public native boolean isInterrupted();
    public final String getName() { return name; }
    public final void setName(String n) { name = n; }
    public final int getPriority() { return priority; }
    public final void setPriority(int p) { if (p < 1 || p > 10) throw new IllegalArgumentException(); priority = p; }
    public final void setDaemon(boolean d) { if (isAlive()) throw new IllegalThreadStateException(); daemon = d; }
    public final boolean isDaemon() { return daemon; }
    public String toString() { return "Thread[" + name + "," + priority + ",main]"; }
}
