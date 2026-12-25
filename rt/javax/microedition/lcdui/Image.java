package javax.microedition.lcdui;
import java.io.*;
public class Image {
    int w, h; short[] pix; byte[] alpha; boolean mutable;
    int swp, lru, swa; static int clock;   // swap-file support (used only when swap = 1)
    Image() {}
    short[] px() { if (pix == null) restore(); lru = ++clock; return pix; }
    void restore() {
        short[] p = new short[w * h]; byte[] a = swa != 0 ? new byte[w * h] : null;
        Gfx.swapRead(swp - 1, p, a);
        pix = p; alpha = a;
    }
    public static Image createImage(int w, int h) {
        if (w <= 0 || h <= 0) throw new IllegalArgumentException();
        Image i = new Image(); i.w = w; i.h = h; i.pix = new short[w * h]; i.mutable = true;
        short[] p = i.pix; for (int k = 0; k < p.length; k++) p[k] = (short) 0xffff;
        return i;
    }
    public static Image createImage(String name) throws IOException {
        InputStream in = new Object().getClass().getResourceAsStream(name);
        if (in == null) throw new IOException("resource not found: " + name);
        byte[] d = readAll(in);
        return createImage(d, 0, d.length);
    }
    static byte[] readAll(InputStream in) throws IOException {
        int n = in.available();
        byte[] b = new byte[n > 0 ? n : 1024]; int len = 0;
        for (;;) {
            if (len == b.length) { byte[] nb = new byte[b.length * 2]; System.arraycopy(b, 0, nb, 0, len); b = nb; }
            int c = in.read(b, len, b.length - len);
            if (c < 0) break;
            len += c;
        }
        if (len != b.length) { byte[] nb = new byte[len]; System.arraycopy(b, 0, nb, 0, len); b = nb; }
        return b;
    }
    public static Image createImage(InputStream in) throws IOException { byte[] d = readAll(in); return createImage(d, 0, d.length); }
    private static String describe(byte[] d, int off, int len) {
        StringBuffer sb = new StringBuffer(" (len ").append(len).append(", data");
        for (int i = 0; i < 12 && i < len && off + i < d.length; i++) { int v = d[off + i] & 255; sb.append(' ').append(Integer.toHexString(v + 256).substring(1)); }
        return sb.append(')').toString();
    }
    public static Image createImage(byte[] d, int off, int len) {
        if (d == null) throw new NullPointerException();
        if (off < 0 || len < 0 || len > d.length - off) throw new ArrayIndexOutOfBoundsException();
        int[] info = new int[3];
        if (Gfx.pngInfo(d, off, len, info) == 0) throw new IllegalArgumentException("unsupported image format" + describe(d, off, len));
        Image i = new Image(); i.w = info[0]; i.h = info[1];
        i.pix = new short[i.w * i.h];
        if (info[2] != 0) i.alpha = new byte[i.w * i.h];
        if (Gfx.pngDecode(d, off, len, i.pix, i.alpha) == 0) throw new IllegalArgumentException("bad image data" + describe(d, off, len) + " " + info[0] + "x" + info[1]);
        i.lru = ++clock;
        return i;
    }
    public static Image createImage(Image src) {
        if (src == null) throw new NullPointerException();
        if (!src.mutable) return src;
        short[] spx = src.px();
        Image i = new Image(); i.w = src.w; i.h = src.h; i.pix = new short[spx.length];
        System.arraycopy(spx, 0, i.pix, 0, spx.length);
        i.lru = ++clock;
        return i;
    }
    public static Image createImage(Image src, int x, int y, int w, int h, int transform) {
        if (src == null) throw new NullPointerException();
        if (x < 0 || y < 0 || w <= 0 || h <= 0 || w > src.w - x || h > src.h - y || transform < 0 || transform > 7) throw new IllegalArgumentException();
        boolean sw = transform >= 4;
        short[] spx = src.px(); byte[] sal = src.alpha;
        Image i = new Image(); i.w = sw ? h : w; i.h = sw ? w : h;
        i.pix = new short[i.w * i.h];
        if (sal != null) i.alpha = new byte[i.w * i.h];
        Gfx.blit(i.pix, i.w, 0, 0, i.w, i.h, spx, src.w, null, x, y, w, h, 0, 0, transform);
        if (sal != null) {
            // copy alpha by treating the plane as a 1-byte-per-pixel image via a temp short plane
            short[] ta = new short[src.w * src.h], tb = new short[i.w * i.h];
            for (int k = 0; k < ta.length; k++) ta[k] = (short) (sal[k] & 0xff);
            Gfx.blit(tb, i.w, 0, 0, i.w, i.h, ta, src.w, null, x, y, w, h, 0, 0, transform);
            for (int k = 0; k < tb.length; k++) i.alpha[k] = (byte) tb[k];
        }
        i.lru = ++clock;
        return i;
    }
    public static Image createRGBImage(int[] rgb, int w, int h, boolean processAlpha) {
        if (rgb == null) throw new NullPointerException();
        if (w <= 0 || h <= 0 || rgb.length < w * h) throw new IllegalArgumentException();
        Image i = new Image(); i.w = w; i.h = h; i.pix = new short[w * h];
        boolean any = false;
        if (processAlpha) for (int k = 0; k < w * h; k++) if ((rgb[k] >>> 24) != 255) { any = true; break; }
        if (any) i.alpha = new byte[w * h];
        for (int k = 0; k < w * h; k++) {
            int c = rgb[k];
            i.pix[k] = (short) (((c >> 8) & 0xf800) | ((c >> 5) & 0x07e0) | ((c >> 3) & 0x1f));
            if (any) i.alpha[k] = (byte) (c >>> 24);
        }
        i.lru = ++clock;
        return i;
    }
    public Graphics getGraphics() { if (!mutable) throw new IllegalStateException("image is immutable"); return new Graphics(this); }
    public int getWidth() { return w; }
    public int getHeight() { return h; }
    public boolean isMutable() { return mutable; }
    public void getRGB(int[] out, int off, int scan, int x, int y, int w, int h) {
        if (out == null) throw new NullPointerException();
        if (x < 0 || y < 0 || w < 0 || h < 0 || w > this.w - x || h > this.h - y) throw new IllegalArgumentException();
        Gfx.getRGB(px(), alpha, this.w, out, off, scan, x, y, w, h);
    }
}
