package javax.microedition.lcdui;
public class Graphics {
    public static final int HCENTER = 1, VCENTER = 2, LEFT = 4, RIGHT = 8, TOP = 16, BOTTOM = 32, BASELINE = 64;
    public static final int SOLID = 0, DOTTED = 1;
    short[] pix; int w, h;
    int tx, ty, x0, y0, x1, y1;       // translation and absolute clip [x0,x1) x [y0,y1)
    int rgb, c565, stroke; Font font = Font.getDefaultFont();
    Graphics(Image im) { pix = im.pix; w = im.w; h = im.h; reset(); }
    Graphics(short[] p, int w, int h) { pix = p; this.w = w; this.h = h; reset(); }
    void reset() { tx = ty = 0; x0 = y0 = 0; x1 = w; y1 = h; setColor(0); stroke = 0; font = Font.getDefaultFont(); }
    public void translate(int x, int y) { tx += x; ty += y; }
    public int getTranslateX() { return tx; }
    public int getTranslateY() { return ty; }
    public void setColor(int r, int g, int b) {
        if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) throw new IllegalArgumentException();
        setColor((r << 16) | (g << 8) | b);
    }
    public void setColor(int c) { rgb = c & 0xffffff; c565 = ((rgb >> 8) & 0xf800) | ((rgb >> 5) & 0x07e0) | ((rgb >> 3) & 0x1f); }
    public void setGrayScale(int v) { if (v < 0 || v > 255) throw new IllegalArgumentException(); setColor(v, v, v); }
    public int getColor() { return rgb; }
    public int getRedComponent() { return (rgb >> 16) & 255; }
    public int getGreenComponent() { return (rgb >> 8) & 255; }
    public int getBlueComponent() { return rgb & 255; }
    public int getGrayScale() { return (getRedComponent() + getGreenComponent() + getBlueComponent()) / 3; }
    public int getDisplayColor(int c) { return c & 0xffffff; }
    public void setStrokeStyle(int s) { if (s != 0 && s != 1) throw new IllegalArgumentException(); stroke = s; }
    public int getStrokeStyle() { return stroke; }
    public void setFont(Font f) { font = f == null ? Font.getDefaultFont() : f; }
    public Font getFont() { return font; }
    public int getClipX() { return x0 - tx; }
    public int getClipY() { return y0 - ty; }
    public int getClipWidth() { return x1 - x0; }
    public int getClipHeight() { return y1 - y0; }
    public void setClip(int x, int y, int cw, int ch) {
        if (cw <= 0 || ch <= 0) { x0 = y0 = x1 = y1 = 0; return; }
        long a = (long) x + tx, b = (long) y + ty, c = a + cw, d = b + ch;
        x0 = a < 0 ? 0 : (a > w ? w : (int) a);
        y0 = b < 0 ? 0 : (b > h ? h : (int) b);
        x1 = c < 0 ? 0 : (c > w ? w : (int) c);
        y1 = d < 0 ? 0 : (d > h ? h : (int) d);
        if (x1 < x0) x1 = x0; if (y1 < y0) y1 = y0;
    }
    public void clipRect(int x, int y, int cw, int ch) {
        if (cw <= 0 || ch <= 0) { x1 = x0; y1 = y0; return; }
        long a = (long) x + tx, b = (long) y + ty, c = a + cw, d = b + ch;
        if (a > x0) x0 = a > w ? w : (int) a;
        if (b > y0) y0 = b > h ? h : (int) b;
        if (c < x1) x1 = c < 0 ? 0 : (int) c;
        if (d < y1) y1 = d < 0 ? 0 : (int) d;
        if (x1 < x0) x1 = x0; if (y1 < y0) y1 = y0;
    }
    public void fillRect(int x, int y, int rw, int rh) {
        if (rw <= 0 || rh <= 0) return;
        long a = (long) x + tx, b = (long) y + ty, c = a + rw, d = b + rh;
        if (a < x0) a = x0; if (b < y0) b = y0; if (c > x1) c = x1; if (d > y1) d = y1;
        if (a < c && b < d) Gfx.fillRect(pix, w, (int) a, (int) b, (int) c, (int) d, c565);
    }
    public void drawLine(int xa, int ya, int xb, int yb) {
        if (stroke == 0 && (ya == yb || xa == xb)) {
            if (ya == yb) { fillRect(Math.min(xa, xb), ya, Math.abs(xb - xa) + 1, 1); } else { fillRect(xa, Math.min(ya, yb), 1, Math.abs(yb - ya) + 1); }
            return;
        }
        Gfx.line(pix, w, x0, y0, x1, y1, xa + tx, ya + ty, xb + tx, yb + ty, c565, stroke);
    }
    public void drawRect(int x, int y, int rw, int rh) {
        if (rw < 0 || rh < 0) return;
        if (stroke == 0) {
            fillRect(x, y, rw + 1, 1); if (rh > 0) fillRect(x, y + rh, rw + 1, 1);
            if (rh > 1) { fillRect(x, y + 1, 1, rh - 1); if (rw > 0) fillRect(x + rw, y + 1, 1, rh - 1); }
        } else { drawLine(x, y, x + rw, y); drawLine(x + rw, y, x + rw, y + rh); drawLine(x + rw, y + rh, x, y + rh); drawLine(x, y + rh, x, y); }
    }
    public void fillTriangle(int xa, int ya, int xb, int yb, int xc, int yc) {
        Gfx.tri(pix, w, x0, y0, x1, y1, xa + tx, ya + ty, xb + tx, yb + ty, xc + tx, yc + ty, c565);
    }
    /** fpjvm helpers for com.nokia.mid.ui.DirectGraphics (ARGB colours). */
    public void fpAlpha(int a) { Gfx.alpha(a); }
    public void fpTriangle(int xa, int ya, int xb, int yb, int xc, int yc) {
        Gfx.tri2(pix, w, x0, y0, x1, y1, xa + tx, ya + ty, xb + tx, yb + ty, xc + tx, yc + ty, c565);
    }
    public void fpPolygon(int[] xs, int xo, int[] ys, int yo, int n) { Gfx.poly(pix, w, x0, y0, x1, y1, xs, xo, ys, yo, n, tx, ty, c565); }
    public void drawArc(int x, int y, int aw, int ah, int st, int ar) { if (aw >= 0 && ah >= 0) Gfx.arc(pix, w, x0, y0, x1, y1, x + tx, y + ty, aw, ah, st, ar, c565, 0); }
    public void fillArc(int x, int y, int aw, int ah, int st, int ar) { if (aw >= 0 && ah >= 0) Gfx.arc(pix, w, x0, y0, x1, y1, x + tx, y + ty, aw, ah, st, ar, c565, 1); }
    public void drawRoundRect(int x, int y, int rw, int rh, int aw, int ah) {
        if (rw < 0 || rh < 0) return;
        int rx = aw <= 0 ? 0 : Math.min(aw / 2, rw / 2), ry = ah <= 0 ? 0 : Math.min(ah / 2, rh / 2);
        if (rx == 0 || ry == 0) { drawRect(x, y, rw, rh); return; }
        drawLine(x + rx, y, x + rw - rx, y); drawLine(x + rx, y + rh, x + rw - rx, y + rh);
        drawLine(x, y + ry, x, y + rh - ry); drawLine(x + rw, y + ry, x + rw, y + rh - ry);
        drawArc(x, y, rx * 2, ry * 2, 90, 90); drawArc(x + rw - rx * 2, y, rx * 2, ry * 2, 0, 90);
        drawArc(x, y + rh - ry * 2, rx * 2, ry * 2, 180, 90); drawArc(x + rw - rx * 2, y + rh - ry * 2, rx * 2, ry * 2, 270, 90);
    }
    public void fillRoundRect(int x, int y, int rw, int rh, int aw, int ah) {
        if (rw <= 0 || rh <= 0) return;
        int rx = aw <= 0 ? 0 : Math.min(aw / 2, rw / 2), ry = ah <= 0 ? 0 : Math.min(ah / 2, rh / 2);
        if (rx == 0 || ry == 0) { fillRect(x, y, rw, rh); return; }
        fillRect(x, y + ry, rw + 1, rh - 2 * ry + 1); fillRect(x + rx, y, rw - 2 * rx + 1, ry); fillRect(x + rx, y + rh - ry + 1, rw - 2 * rx + 1, ry);
        fillArc(x, y, rx * 2, ry * 2, 90, 90); fillArc(x + rw - rx * 2, y, rx * 2, ry * 2, 0, 90);
        fillArc(x, y + rh - ry * 2, rx * 2, ry * 2, 180, 90); fillArc(x + rw - rx * 2, y + rh - ry * 2, rx * 2, ry * 2, 270, 90);
    }
    private int ax(int x, int width, int anchor) { if ((anchor & HCENTER) != 0) return x - width / 2; if ((anchor & RIGHT) != 0) return x - width; return x; }
    private int ay(int y, int height, int anchor) { if ((anchor & BOTTOM) != 0) return y - height; if ((anchor & VCENTER) != 0) return y - height / 2; return y; }
    public void drawString(String s, int x, int y, int anchor) { drawSubstring(s, 0, s.length(), x, y, anchor); }
    public void drawSubstring(String s, int off, int len, int x, int y, int anchor) {
        if (s == null) throw new NullPointerException();
        if (off < 0 || len < 0 || len > s.length() - off) throw new StringIndexOutOfBoundsException();
        int sw = Gfx.stringWidth(font.idx, s, off, len), fh = font.getHeight();
        int px = ax(x, sw, anchor), py;
        if ((anchor & BASELINE) != 0) py = y - font.getBaselinePosition(); else py = ay(y, fh, anchor);
        px += tx; py += ty;
        Gfx.text(pix, w, x0, y0, x1, y1, font.idx, s, off, len, px, py, c565);
        if (font.isBold()) Gfx.text(pix, w, x0, y0, x1, y1, font.idx, s, off, len, px + 1, py, c565);
        if (font.isUnderlined()) { int uy = py + font.getBaselinePosition() + 1; int a = Math.max(px, x0), b = Math.min(px + sw, x1); if (uy >= y0 && uy < y1 && a < b) Gfx.fillRect(pix, w, a, uy, b, uy + 1, c565); }
    }
    public void drawChar(char c, int x, int y, int anchor) { drawString(String.valueOf(c), x, y, anchor); }
    public void drawChars(char[] d, int off, int len, int x, int y, int anchor) { drawSubstring(new String(d, off, len), 0, len, x, y, anchor); }
    public void drawImage(Image im, int x, int y, int anchor) {
        if (im == null) throw new NullPointerException();
        Gfx.blit(pix, w, x0, y0, x1, y1, im.px(), im.w, im.alpha, 0, 0, im.w, im.h, ax(x, im.w, anchor) + tx, ay(y, im.h, anchor) + ty, 0);
    }
    public void drawRegion(Image im, int sx, int sy, int sw, int sh, int tr, int dx, int dy, int anchor) {
        if (im == null) throw new NullPointerException();
        if (tr < 0 || tr > 7 || sx < 0 || sy < 0 || sw < 0 || sh < 0 || sw > im.w - sx || sh > im.h - sy) throw new IllegalArgumentException();
        int tw = tr >= 4 ? sh : sw, th = tr >= 4 ? sw : sh;
        Gfx.blit(pix, w, x0, y0, x1, y1, im.px(), im.w, im.alpha, sx, sy, sw, sh, ax(dx, tw, anchor) + tx, ay(dy, th, anchor) + ty, tr);
    }
    public void drawRGB(int[] rgb, int off, int scan, int x, int y, int rw, int rh, boolean alpha) {
        if (rgb == null) throw new NullPointerException();
        if (rw <= 0 || rh <= 0) return;
        Gfx.drawRGB(pix, w, x0, y0, x1, y1, rgb, off, scan, x + tx, y + ty, rw, rh, alpha ? 1 : 0);
    }
    /** Fast zero-conversion raw little-endian RGB565 byte[] blit (used by UsbCast / DirectGraphics). */
    public void fpBlit565(byte[] px, int off, int scan, int x, int y, int rw, int rh) {
        if (px == null) throw new NullPointerException();
        if (rw <= 0 || rh <= 0) return;
        Gfx.blit565(pix, w, x0, y0, x1, y1, px, off, scan, x + tx, y + ty, rw, rh);
    }
    public void copyArea(int xs, int ys, int cw, int ch, int xd, int yd, int anchor) {
        long sx = (long) xs + tx, sy = (long) ys + ty;
        if (cw <= 0 || ch <= 0 || sx < 0 || sy < 0 || sx + cw > w || sy + ch > h) throw new IllegalArgumentException();
        short[] t = new short[cw * ch];
        Gfx.blit(t, cw, 0, 0, cw, ch, pix, w, null, (int) sx, (int) sy, cw, ch, 0, 0, 0);
        Gfx.blit(pix, w, x0, y0, x1, y1, t, cw, null, 0, 0, cw, ch, ax(xd, cw, anchor) + tx, ay(yd, ch, anchor) + ty, 0);
    }
}
