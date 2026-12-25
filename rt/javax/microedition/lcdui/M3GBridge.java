package javax.microedition.lcdui;
/** Lets the m3g package reach the pixel buffers of Image and Graphics. */
public final class M3GBridge {
    public static short[] pix(Image i) { return i.px(); }
    public static byte[] alpha(Image i) { return i.alpha; }
    public static int tick() { return ++Image.clock; }
    public static void swapRead(int off, short[] p, byte[] a) { Gfx.swapRead(off, p, a); }
    public static short[] pix(Graphics g) { return g.pix; }
    public static int stride(Graphics g) { return g.w; }
    public static int height(Graphics g) { return g.h; }
    public static int tx(Graphics g) { return g.tx; }
    public static int ty(Graphics g) { return g.ty; }
    public static int clipX0(Graphics g) { return g.x0; }
    public static int clipY0(Graphics g) { return g.y0; }
    public static int clipX1(Graphics g) { return g.x1; }
    public static int clipY1(Graphics g) { return g.y1; }
}
