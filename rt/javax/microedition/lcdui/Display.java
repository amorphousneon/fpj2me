package javax.microedition.lcdui;
import java.util.Vector;
import javax.microedition.midlet.MIDlet;
public class Display implements Runnable {
    static Display instance; static Thread uiThread;
    MIDlet midlet; Displayable current; volatile boolean dirty;
    Vector serial = new Vector(); Image screenBuf; Object lock = new Object();
    public static final int LIST_ELEMENT = 1, CHOICE_GROUP_ELEMENT = 2, ALERT = 3, COLOR_BACKGROUND = 0, COLOR_FOREGROUND = 1, COLOR_HIGHLIGHTED_BACKGROUND = 2, COLOR_HIGHLIGHTED_FOREGROUND = 3, COLOR_BORDER = 4, COLOR_HIGHLIGHTED_BORDER = 5;
    private Display() {}
    public static Display getDisplay(MIDlet m) {
        if (instance == null) { instance = new Display(); instance.midlet = m; uiThread = new Thread(instance); uiThread.start(); }
        return instance;
    }
    public Displayable getCurrent() { return current; }
    public void setCurrent(Displayable d) {
        if (d == null) return;
        Displayable old;
        synchronized (this) {
            old = current;
            if (old == d) { dirty = true; return; }
            d.display = this;
            current = d;
            dirty = true;
        }
        /* showNotify/hideNotify are delivered later on the UI thread, never inside this call (the spec says the change
           takes effect after setCurrent returns). Games call setCurrent from startApp and rely on that: their
           showNotify calls startApp again, and a synchronous call would run it twice at once. */
        if (old != null) { if (old instanceof Canvas) notifyLater(old, false); else old.hidden(); }
        Gfx.diagDispatch(2); /* mark current != null without counting a key dispatch */
        if (d instanceof Canvas) notifyLater(d, true); else d.shown();
    }
    private void notifyLater(final Displayable d, final boolean show) {
        callSerially(new Runnable() { public void run() { if (show) d.shown(); else d.hidden(); } });
    }
    public void setCurrent(Alert a, Displayable next) {
        if (a == null || next == null) throw new NullPointerException();
        a.next = next; setCurrent(a);
    }
    public void setCurrentItem(Item i) {}
    public void callSerially(Runnable r) { synchronized (serial) { serial.addElement(r); } }
    public boolean isColor() { return true; }
    public int numColors() { return 65536; }
    public int numAlphaLevels() { return 256; }
    public int getColor(int c) { switch (c) { case COLOR_BACKGROUND: return 0xffffff; case COLOR_HIGHLIGHTED_BACKGROUND: return 0x000080; case COLOR_HIGHLIGHTED_FOREGROUND: return 0xffffff; } return 0; }
    public int getBorderStyle(boolean h) { return Graphics.SOLID; }
    public int getBestImageWidth(int t) { return 16; }
    public int getBestImageHeight(int t) { return 16; }
    public boolean flashBacklight(int d) { return true; }
    public boolean vibrate(int d) { return true; }
    private Displayable lastPainted;
    void paintNow() {
        Image im;
        synchronized (this) {
            Displayable c = current;
            if (c == null) return;
            // game canvases use the midlet resolution; the system screens (lists, forms, alerts, text boxes) are laid out at the LCD's own resolution
            int bw = c instanceof Canvas ? Gfx.screenW() : Gfx.lcdW(), bh = c instanceof Canvas ? Gfx.screenH() : Gfx.lcdH();
            if (screenBuf == null || screenBuf.w != bw || screenBuf.h != bh) screenBuf = Image.createImage(bw, bh);
            dirty = false;
            if (c != lastPainted) { lastPainted = c; Graphics cg = screenBuf.getGraphics(); cg.setColor(0xffffff); cg.fillRect(0, 0, bw, bh); }   // a newly shown screen starts on a clean white page
            c.paintTo(screenBuf);
            im = screenBuf;
        }
        present(im);
    }
    public static int fpScreenW() { return Gfx.screenW(); }
    public static int fpScreenH() { return Gfx.screenH(); }
    public static void fpPresent(Image im) { present(im); }
    static void present(Image im) {
        Gfx.swapFrame(Image.clock);
        for (;;) {
            int w = Gfx.present(im.pix, im.w, im.h);
            if (w <= 0) break;
            try { Thread.sleep(w); } catch (InterruptedException e) {}
        }
    }
    public void run() {
        int idle = 0;
        for (;;) {
            boolean did = false;
            int k;
            for (int kn = 0; kn < 4 && (k = Gfx.pollKey()) >= 0; kn++) {
                did = true;
                Displayable c = current;
                Gfx.diagDispatch(c != null ? 1 : 0);
                try { if (c != null) synchronized (this) { c.keyEvent((k >> 1) - 512, (k & 1) != 0); } } catch (Throwable t) { report(t); }
            }
            for (int sn = 0; sn < 4; sn++) {
                Runnable r = null;
                synchronized (serial) { if (serial.size() > 0) { r = (Runnable) serial.elementAt(0); serial.removeElementAt(0); } }
                if (r == null) break;
                did = true; try { r.run(); } catch (Throwable t) { report(t); }
            }
            Displayable c = current;
            if (c != null) { try { c.tick(); } catch (Throwable t) { report(t); } }
            if (dirty && c != null) { did = true; try { paintNow(); } catch (Throwable t) { report(t); } }
            if (!did) { try { Thread.sleep(idle < 4 ? 1 : 4); } catch (InterruptedException e) {} idle++; } else idle = 0;
        }
    }
    static void report(Throwable t) {
        String s = String.valueOf(t);
        Gfx.logErr(s);
        System.out.println("UI thread exception: " + s);
        t.printStackTrace();
    }
}
