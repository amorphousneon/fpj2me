package com.nokia.mid.ui;
import javax.microedition.lcdui.*;
public class DirectUtils {
    public static DirectGraphics getDirectGraphics(Graphics g) { return new DG(g); }
    public static Graphics getDrawGraphics(Image img) { return img.getGraphics(); }
    public static Image createImage(int w, int h, int argb) {
        Image i = Image.createImage(w, h);
        Graphics g = i.getGraphics();
        g.setColor(argb & 0xffffff);
        g.fillRect(0, 0, w, h);
        return i;
    }
    public static Image createImage(byte[] d, int off, int len) {
        Image s = Image.createImage(d, off, len);
        Image i = Image.createImage(s.getWidth(), s.getHeight());
        i.getGraphics().drawImage(s, 0, 0, Graphics.TOP | Graphics.LEFT);
        return i;
    }
    static final class DG implements DirectGraphics {
        final Graphics g; int argb = 0xff000000;
        DG(Graphics g) { this.g = g; }
        public void setARGBColor(int c) { argb = c; g.setColor(c & 0xffffff); }
        public int getAlphaComponent() { return argb >>> 24; }
        public int getNativePixelFormat() { return TYPE_USHORT_565_RGB; }
        private static final int[] TR_TAB = {
            0, 2, 1, 3, /* rot 0:   none, H, V, HV */
            6, 4, 7, 5, /* rot 90 CCW */
            3, 1, 2, 0, /* rot 180 */
            5, 7, 4, 6  /* rot 270 CW */
        };
        private static int nokiaToMidp(int m) {
            int rot = m & 0x1ff;
            int ri = rot == 90 ? 1 : rot == 180 ? 2 : rot == 270 ? 3 : 0;
            int f = ((m & FLIP_HORIZONTAL) != 0 ? 1 : 0) | ((m & FLIP_VERTICAL) != 0 ? 2 : 0);
            return TR_TAB[(ri << 2) | f];
        }
        public void drawImage(Image img, int x, int y, int anchor, int m) {
            g.drawRegion(img, 0, 0, img.getWidth(), img.getHeight(), nokiaToMidp(m), x, y, anchor);
        }
        private static int[] transformPixels(int[] src, int w, int h, int m) {
            int t = nokiaToMidp(m);
            if (t == 0) return src;
            boolean sw = t >= 4;
            int dw = sw ? h : w, dh = sw ? w : h;
            int[] dst = new int[dw * dh];
            for (int j = 0; j < dh; j++) {
                for (int i = 0; i < dw; i++) {
                    int sx, sy;
                    switch (t) {
                    case 1: sx = i; sy = h - 1 - j; break;
                    case 2: sx = w - 1 - i; sy = j; break;
                    case 3: sx = w - 1 - i; sy = h - 1 - j; break;
                    case 4: sx = j; sy = i; break;
                    case 5: sx = j; sy = h - 1 - i; break;
                    case 6: sx = w - 1 - j; sy = i; break;
                    default: sx = w - 1 - j; sy = h - 1 - i; break;
                    }
                    dst[j * dw + i] = src[sy * w + sx];
                }
            }
            return dst;
        }
        public void drawPixels(int[] p, boolean tr, int off, int scan, int x, int y, int w, int h, int m, int f) {
            if (w <= 0 || h <= 0) return;
            int t = nokiaToMidp(m);
            if (f == TYPE_INT_8888_ARGB && t == 0) { g.drawRGB(p, off, scan, x, y, w, h, tr); return; }
            int[] a = new int[w * h];
            for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) a[j * w + i] = (f == TYPE_INT_8888_ARGB) ? p[off + j * scan + i] : (p[off + j * scan + i] | 0xff000000);
            int[] out = transformPixels(a, w, h, m);
            int rw = t >= 4 ? h : w, rh = t >= 4 ? w : h;
            g.drawRGB(out, 0, rw, x, y, rw, rh, f == TYPE_INT_8888_ARGB && tr);
        }
        public void drawPixels(short[] p, boolean tr, int off, int scan, int x, int y, int w, int h, int m, int f) {
            if (w <= 0 || h <= 0) return;
            int[] a = new int[w * h];
            for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
                int v = p[off + j * scan + i] & 0xffff, c;
                if (f == TYPE_USHORT_4444_ARGB) c = ((v >> 12) * 17 << 24) | (((v >> 8) & 15) * 17 << 16) | (((v >> 4) & 15) * 17 << 8) | ((v & 15) * 17);
                else if (f == TYPE_USHORT_1555_ARGB) c = ((v & 0x8000) != 0 ? 0xff000000 : 0) | (((v >> 10) & 31) * 255 / 31 << 16) | (((v >> 5) & 31) * 255 / 31 << 8) | ((v & 31) * 255 / 31);
                else if (f == TYPE_USHORT_555_RGB) c = 0xff000000 | (((v >> 10) & 31) * 255 / 31 << 16) | (((v >> 5) & 31) * 255 / 31 << 8) | ((v & 31) * 255 / 31);
                else if (f == TYPE_USHORT_444_RGB) c = 0xff000000 | (((v >> 8) & 15) * 17 << 16) | (((v >> 4) & 15) * 17 << 8) | ((v & 15) * 17);
                else c = 0xff000000 | (((v >> 11) & 31) * 255 / 31 << 16) | (((v >> 5) & 63) * 255 / 63 << 8) | ((v & 31) * 255 / 31);
                a[j * w + i] = c;
            }
            int t = nokiaToMidp(m);
            int[] out = transformPixels(a, w, h, m);
            int rw = t >= 4 ? h : w, rh = t >= 4 ? w : h;
            g.drawRGB(out, 0, rw, x, y, rw, rh, tr);
        }
        private static native void dpx(byte[] p, byte[] mask, int[] out, int off, int scan, int w, int h, int bits, int mode, int m);
        private static final Object DRAW_LOCK = new Object();
        private static int[] scratch = new int[0];
        public void drawPixels(byte[] p, byte[] mask, int off, int scan, int x, int y, int w, int h, int m, int f) {
            if (p == null) throw new NullPointerException();
            if (w <= 0 || h <= 0) return;
            if (mask == null && m == 0 && f == TYPE_USHORT_565_RGB) {
                g.fpBlit565(p, off, scan, x, y, w, h);
                return;
            }
            int bits = f == TYPE_BYTE_1_GRAY || f == TYPE_BYTE_1_GRAY_VERTICAL ? 1 : f == TYPE_BYTE_2_GRAY ? 2 : f == TYPE_BYTE_4_GRAY ? 4 : 8;
            int mode = f == TYPE_BYTE_1_GRAY_VERTICAL ? 1 : f == TYPE_BYTE_332_RGB ? 2 : 0;
            synchronized (DRAW_LOCK) {
                if (scratch.length < w * h) scratch = new int[w * h];
                dpx(p, mask, scratch, off, scan, w, h, bits, mode, m);
                int rot = m & 0x1ff, rw = w, rh = h;
                if (rot == 90 || rot == 270) { rw = h; rh = w; }
                g.drawRGB(scratch, 0, rw, x, y, rw, rh, mask != null);
            }
        }
        private boolean vis() { return (argb >>> 24) != 0; }
        private void col(int c) { argb = c; g.setColor(c & 0xffffff); }
        public void drawPolygon(int[] xs, int xo, int[] ys, int yo, int n, int c) {
            if (n < 2) return; col(c); if (!vis()) return;
            synchronized (DRAW_LOCK) {
                g.fpAlpha(argb >>> 24);
                for (int i = 0; i < n; i++) { int j = (i + 1) % n; g.drawLine(xs[xo + i], ys[yo + i], xs[xo + j], ys[yo + j]); }
                g.fpAlpha(255);
            }
        }
        public void drawTriangle(int x1, int y1, int x2, int y2, int x3, int y3, int c) {
            col(c); if (!vis()) return;
            synchronized (DRAW_LOCK) {
                g.fpAlpha(argb >>> 24);
                g.drawLine(x1, y1, x2, y2); g.drawLine(x2, y2, x3, y3); g.drawLine(x3, y3, x1, y1);
                g.fpAlpha(255);
            }
        }
        public void fillPolygon(int[] xs, int xo, int[] ys, int yo, int n, int c) {
            if (n < 3) return; col(c); if (!vis()) return;
            synchronized (DRAW_LOCK) {
                g.fpAlpha(argb >>> 24);
                g.fpPolygon(xs, xo, ys, yo, n);
                g.fpAlpha(255);
            }
        }
        public void fillTriangle(int x1, int y1, int x2, int y2, int x3, int y3, int c) {
            col(c); if (!vis()) return;
            synchronized (DRAW_LOCK) {
                g.fpAlpha(argb >>> 24);
                g.fpTriangle(x1, y1, x2, y2, x3, y3);
                g.fpAlpha(255);
            }
        }
        public void getPixels(int[] p, int off, int scan, int x, int y, int w, int h, int f) { }
        public void getPixels(short[] p, int off, int scan, int x, int y, int w, int h, int f) { }
        public void getPixels(byte[] p, byte[] mask, int off, int scan, int x, int y, int w, int h, int f) { }
    }
}
