package javax.microedition.lcdui.game;
import javax.microedition.lcdui.*;
public class Sprite extends Layer {
    public static final int TRANS_NONE = 0, TRANS_MIRROR_ROT180 = 1, TRANS_MIRROR = 2, TRANS_ROT180 = 3, TRANS_MIRROR_ROT270 = 4, TRANS_ROT90 = 5, TRANS_ROT270 = 6, TRANS_MIRROR_ROT90 = 7;
    private Image img; private int fw, fh, frame, nframes, tr, rx, ry, cx, cy, cw, ch; private int[] seq; private int seqIdx;
    public Sprite(Image im) { this(im, im.getWidth(), im.getHeight()); }
    public Sprite(Image im, int fw, int fh) { super(fw, fh); init(im, fw, fh); }
    public Sprite(Sprite s) { super(s.fw, s.fh); init(s.img, s.fw, s.fh); frame = s.frame; seq = s.seq; seqIdx = s.seqIdx; x = s.x; y = s.y; visible = s.visible; defineCollisionRectangle(s.cx, s.cy, s.cw, s.ch); rx = s.rx; ry = s.ry; setTransform(s.tr); }
    private void init(Image im, int fw, int fh) {
        if (im == null) throw new NullPointerException();
        if (fw < 1 || fh < 1 || im.getWidth() % fw != 0 || im.getHeight() % fh != 0) throw new IllegalArgumentException();
        img = im; this.fw = fw; this.fh = fh; w = fw; h = fh; nframes = (im.getWidth() / fw) * (im.getHeight() / fh);
        seq = new int[nframes]; for (int i = 0; i < nframes; i++) seq[i] = i; frame = 0; seqIdx = 0; cx = 0; cy = 0; cw = fw; ch = fh; tr = 0; rx = 0; ry = 0;
    }
    public void setImage(Image im, int nfw, int nfh) {
        int oldFrames = nframes; int oldRefX = getRefPixelX(), oldRefY = getRefPixelY();
        int oldTr = tr, oldFrame = frame; int[] oldSeq = seq; int oldSeqIdx = seqIdx;
        init(im, nfw, nfh);
        tr = oldTr;
        if (tr >= 4) { w = fh; h = fw; } else { w = fw; h = fh; }
        if (nframes >= oldFrames) { frame = oldFrame; seq = oldSeq; seqIdx = oldSeqIdx; }
        setRefPixelPosition(oldRefX, oldRefY);
    }
    public void defineReferencePixel(int a, int b) { rx = a; ry = b; }
    public void setRefPixelPosition(int a, int b) { int[] p = tp(rx, ry); x = a - p[0]; y = b - p[1]; }
    public int getRefPixelX() { return x + tp(rx, ry)[0]; }
    public int getRefPixelY() { return y + tp(rx, ry)[1]; }
    private int[] tp(int px, int py) {
        switch (tr) { case 1: return new int[] { px, fh - 1 - py }; case 2: return new int[] { fw - 1 - px, py }; case 3: return new int[] { fw - 1 - px, fh - 1 - py };
            case 4: return new int[] { py, px }; case 5: return new int[] { fh - 1 - py, px }; case 6: return new int[] { py, fw - 1 - px }; case 7: return new int[] { fh - 1 - py, fw - 1 - px }; }
        return new int[] { px, py };
    }
    public void setFrame(int f) { if (f < 0 || f >= seq.length) throw new IndexOutOfBoundsException(); seqIdx = f; frame = seq[f]; }
    public final int getFrame() { return seqIdx; }
    public int getRawFrameCount() { return nframes; }
    public int getFrameSequenceLength() { return seq.length; }
    public void nextFrame() { seqIdx = (seqIdx + 1) % seq.length; frame = seq[seqIdx]; }
    public void prevFrame() { seqIdx = (seqIdx + seq.length - 1) % seq.length; frame = seq[seqIdx]; }
    public void setFrameSequence(int[] s) {
        if (s == null) { seq = new int[nframes]; for (int i = 0; i < nframes; i++) seq[i] = i; seqIdx = 0; frame = 0; return; }
        if (s.length < 1) throw new IllegalArgumentException();
        for (int i = 0; i < s.length; i++) if (s[i] < 0 || s[i] >= nframes) throw new ArrayIndexOutOfBoundsException();
        seq = new int[s.length]; System.arraycopy(s, 0, seq, 0, s.length); seqIdx = 0; frame = seq[0];
    }
    public void setTransform(int t) {
        if (t < 0 || t > 7) throw new IllegalArgumentException();
        int ax = getRefPixelX(), ay = getRefPixelY(); tr = t;
        if (t >= 4) { w = fh; h = fw; } else { w = fw; h = fh; }
        setRefPixelPosition(ax, ay);
    }
    public void defineCollisionRectangle(int a, int b, int c, int d) { if (c < 0 || d < 0) throw new IllegalArgumentException(); cx = a; cy = b; cw = c; ch = d; }
    private int[] crect() {
        if (cw == 0 || ch == 0) return new int[] { x, y, x, y };
        int x0 = cx, y0 = cy, x1 = cx + cw - 1, y1 = cy + ch - 1;
        int[] a = tp(x0, y0), b = tp(x1, y1);
        return new int[] { x + Math.min(a[0], b[0]), y + Math.min(a[1], b[1]), x + Math.max(a[0], b[0]) + 1, y + Math.max(a[1], b[1]) + 1 };
    }
    public final boolean collidesWith(Sprite s, boolean pixel) {
        if (!visible || !s.visible) return false;
        int[] a = crect(), b = s.crect();
        return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
    }
    public final boolean collidesWith(TiledLayer t, boolean pixel) {
        if (!visible || !t.isVisible()) return false;
        int[] a = crect();
        if (a[2] <= a[0] || a[3] <= a[1]) return false;
        int tw = t.getCellWidth(), th = t.getCellHeight();
        if (a[2] - 1 < t.getX() || a[3] - 1 < t.getY()) return false;
        int c0 = Math.max(0, (a[0] - t.getX()) / tw), c1 = Math.min(t.getColumns() - 1, (a[2] - 1 - t.getX()) / tw);
        int r0 = Math.max(0, (a[1] - t.getY()) / th), r1 = Math.min(t.getRows() - 1, (a[3] - 1 - t.getY()) / th);
        for (int r = r0; r <= r1; r++) for (int c = c0; c <= c1; c++) if (t.getCell(c, r) != 0) return true;
        return false;
    }
    public final boolean collidesWith(Image im, int ix, int iy, boolean pixel) {
        if (!visible) return false;
        int[] a = crect(); return a[0] < ix + im.getWidth() && ix < a[2] && a[1] < iy + im.getHeight() && iy < a[3];
    }
    public final void paint(Graphics g) {
        if (g == null) throw new NullPointerException();
        if (!visible) return;
        int cols = img.getWidth() / fw;
        g.drawRegion(img, (frame % cols) * fw, (frame / cols) * fh, fw, fh, tr, x, y, Graphics.TOP | Graphics.LEFT);
    }
}
