package java.util;
public class Timer implements Runnable {
    private Vector tasks = new Vector(); private boolean dead; private Thread t; private int failures;
    public Timer() { t = new Thread(this); t.start(); }
    public void run() {
        for (;;) {
            TimerTask due = null; long wait = 1000;
            synchronized (this) {
                if (dead) return;
                long now = System.currentTimeMillis();
                for (int i = 0; i < tasks.size(); i++) {
                    TimerTask k = (TimerTask) tasks.elementAt(i);
                    if (k.cancelled) { tasks.removeElementAt(i--); continue; }
                    if (k.next <= now) {
                        if (due == null || k.next < due.next) due = k;
                    } else if (k.next - now < wait) wait = k.next - now;
                }
                if (due != null) {
                    if (due.period > 0) due.next = now + due.period;
                    else { due.cancelled = true; tasks.removeElement(due); }
                }
            }
            if (due != null) {
                try { due.run(); }
                catch (Throwable e) {
                    /* Phone VMs were lenient: only the failing task is dropped, the Timer and its other tasks keep running
                       (games switch screens and leave an old task behind that fails on a cleared field). */
                    synchronized (this) { due.cancelled = true; tasks.removeElement(due); }
                    if (failures++ < 3) { System.out.println("TimerTask dropped:"); System.out.println(e.getClass().getName()); if (e.getMessage() != null) System.out.println(e.getMessage()); String w = e.fpWhere(); System.out.println(w != null ? w : "(no trace)"); }   /* one item per line: the phone screen clips long lines */
                }
                continue;
            }
            synchronized (this) {
                if (dead) return;
                try { this.wait(wait < 1 ? 1 : wait > 1000 ? 1000 : wait); } catch (InterruptedException e) {}
            }
        }
    }
    private synchronized void add(TimerTask k, long first, long period) {
        if (dead) throw new IllegalStateException("Timer cancelled");
        if (k.scheduled) throw new IllegalStateException("Task already scheduled");
        k.scheduled = true; k.next = System.currentTimeMillis() + first; k.period = period; tasks.addElement(k);
        this.notify();
    }
    public void schedule(TimerTask k, long delay) { if (delay < 0) throw new IllegalArgumentException(); add(k, delay, 0); }
    public void schedule(TimerTask k, long delay, long period) { if (delay < 0 || period <= 0) throw new IllegalArgumentException(); add(k, delay, period); }
    public void schedule(TimerTask k, Date at) { add(k, Math.max(0, at.getTime() - System.currentTimeMillis()), 0); }
    public void schedule(TimerTask k, Date at, long period) { add(k, Math.max(0, at.getTime() - System.currentTimeMillis()), period); }
    public void scheduleAtFixedRate(TimerTask k, long delay, long period) { schedule(k, delay, period); }
    public void scheduleAtFixedRate(TimerTask k, Date at, long period) { schedule(k, at, period); }
    public synchronized void cancel() { dead = true; tasks.removeAllElements(); this.notify(); }
}
