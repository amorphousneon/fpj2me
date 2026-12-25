package com.nokia.mid.m3d;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

/**
 * Nokia M3D (Series 40 "Nokia 3D" API): a small fixed-point OpenGL ES 1.0 style interface, implemented here
 * as a plain-Java software rasterizer (colour + depth buffer, flat colour or texture, back-face culling).
 * Written from the call patterns of old games; unsupported state is accepted and ignored.
 */
public class M3D {
    public static final int COLOR_BUFFER_BIT = 16384, DEPTH_BUFFER_BIT = 256;
    private int w, h;
    private int[] col; private int[] dep;
    private int clearArgb = 0xffffffff;
    private int vx, vy, vw, vh;
    /** m3d_all_float = 1 in fpjvm.cfg: matrices are floats (accurate); otherwise the game's 16.16 integers stay integers. */
    private static final boolean ALLF = optf() != 0;
    private static native int optf();
    private float[][] mvStack = ALLF ? new float[16][16] : null; private int mvTop;
    private float[][] prStack = ALLF ? new float[4][16] : null; private int prTop;
    private int[][] imv = ALLF ? null : new int[16][16], ipr = ALLF ? null : new int[4][16];
    private boolean projMode;
    private int curColor = 0xffffffff;
    private boolean depthTest, cull, tex2d, vArr, tArr;
    private int cullMode = 1029;
    private byte[] vp, tp; private int vSize = 3, vStride, tSize = 2, tStride;
    private Texture bound;

    public static M3D createInstance() {
        M3D m = new M3D();
        if (ALLF) { ident(m.mvStack[0]); ident(m.prStack[0]); } else { identi(m.imv[0]); identi(m.ipr[0]); }
        return m;
    }
    private static void identi(int[] m) { for (int i = 0; i < 16; i++) m[i] = 0; m[0] = m[5] = m[10] = m[15] = 65536; }
    private int[] curi() { return projMode ? ipr[prTop] : imv[mvTop]; }

    private static void ident(float[] m) { for (int i = 0; i < 16; i++) m[i] = 0; m[0] = m[5] = m[10] = m[15] = 1f; }
    private float[] cur() { return projMode ? prStack[prTop] : mvStack[mvTop]; }

    public void setupBuffers(int flags, int width, int height) {
        if (width <= 0 || height <= 0) throw new IllegalArgumentException();
        w = width; h = height; col = new int[w * h]; dep = new int[w * h]; vx = 0; vy = 0; vw = w; vh = h;
        if (ALLF) { if (mvStack[0][0] == 0) { ident(mvStack[0]); ident(prStack[0]); } } else if (imv[0][0] == 0) { identi(imv[0]); identi(ipr[0]); }
    }
    public void removeBuffers() { col = null; dep = null; }
    public void clearColor4ub(byte r, byte g, byte b, byte a) { clearArgb = ((a & 255) << 24) | ((r & 255) << 16) | ((g & 255) << 8) | (b & 255); }
    public void clear(int mask) {
        if (col == null) return;
        if ((mask & COLOR_BUFFER_BIT) != 0) fillInts(col, clearArgb);
        if ((mask & DEPTH_BUFFER_BIT) != 0) fillInts(dep, 0x7fffffff);
    }
    private static void fillInts(int[] a, int v) {   // doubling arraycopy: a handful of bytecodes instead of one per pixel
        int n = a.length; if (n == 0) return; a[0] = v;
        for (int k = 1; k < n; k <<= 1) System.arraycopy(a, 0, a, k, Math.min(k, n - k));
    }
    public void color4ub(byte r, byte g, byte b, byte a) { curColor = ((a & 255) << 24) | ((r & 255) << 16) | ((g & 255) << 8) | (b & 255); }
    public void viewport(int x, int y, int width, int height) { vx = x; vy = y; vw = width; vh = height; }
    public void enable(int cap) { if (cap == 2929) depthTest = true; else if (cap == 2884) cull = true; else if (cap == 3553) tex2d = true; }
    public void disable(int cap) { if (cap == 2929) depthTest = false; else if (cap == 2884) cull = false; else if (cap == 3553) tex2d = false; }
    public void enableClientState(int a) { if (a == 32884) vArr = true; else if (a == 32888) tArr = true; }
    public void disableClientState(int a) { if (a == 32884) vArr = false; else if (a == 32888) tArr = false; }
    public void cullFace(int m) { cullMode = m; }
    public void bindTexture(int target, Texture t) { bound = t; }
    public void vertexPointerub(int size, int stride, byte[] p) { vSize = size; vStride = stride; vp = p; }
    public void texCoordPointerub(int size, int stride, byte[] p) { tSize = size; tStride = stride; tp = p; }

    public void matrixMode(int m) { projMode = (m == 5889); }
    public void loadIdentity() { if (ALLF) ident(cur()); else identi(curi()); }
    public void pushMatrix() {
        if (!ALLF) {
            if (projMode) { if (prTop + 1 < ipr.length) { System.arraycopy(ipr[prTop], 0, ipr[prTop + 1], 0, 16); prTop++; } }
            else if (mvTop + 1 < imv.length) { System.arraycopy(imv[mvTop], 0, imv[mvTop + 1], 0, 16); mvTop++; }
            return;
        }
        if (projMode) { if (prTop + 1 < prStack.length) { System.arraycopy(prStack[prTop], 0, prStack[prTop + 1], 0, 16); prTop++; } }
        else if (mvTop + 1 < mvStack.length) { System.arraycopy(mvStack[mvTop], 0, mvStack[mvTop + 1], 0, 16); mvTop++; }
    }
    public void popMatrix() { if (projMode) { if (prTop > 0) prTop--; } else if (mvTop > 0) mvTop--; }

    /** m = m * t (column-major, as in OpenGL). */
    private final float[] tmp = new float[16];
    private static native void mulm(float[] m, float[] t);
    private void mul(float[] t) { mulm(cur(), t); }
    private static native void transl(float[] m, float x, float y, float z);
    private static native void scal(float[] m, float x, float y, float z);
    private static native void imul(int[] m, int[] t);
    private static native void itransl(int[] m, int x, int y, int z);
    private static native void iscal(int[] m, int x, int y, int z);
    private static native void irot(int[] m, int angle, int x, int y, int z);
    private static native void ifrus(int[] m, int l, int r, int b, int t, int n, int f);
    public void translatexi(int x, int y, int z) { if (!ALLF) { itransl(curi(), x, y, z); return; } transl(cur(), x / 65536f, y / 65536f, z / 65536f); }
    public void scalexi(int x, int y, int z) { if (!ALLF) { iscal(curi(), x, y, z); return; } scal(cur(), x / 65536f, y / 65536f, z / 65536f); }
    public void rotatexi(int angle, int x, int y, int z) {
        if (!ALLF) { irot(curi(), angle, x, y, z); return; }
        float a = angle / 65536f * 0.017453292f, ax = x / 65536f, ay = y / 65536f, az = z / 65536f;
        float len = (float) Math.sqrt(ax * ax + ay * ay + az * az); if (len == 0) return;
        ax /= len; ay /= len; az /= len;
        float c = (float) Math.cos(a), s = (float) Math.sin(a), k = 1 - c;
        float[] t = tmp; ident(t); t[15] = 0;
        t[0] = ax * ax * k + c; t[1] = ay * ax * k + az * s; t[2] = az * ax * k - ay * s;
        t[4] = ax * ay * k - az * s; t[5] = ay * ay * k + c; t[6] = az * ay * k + ax * s;
        t[8] = ax * az * k + ay * s; t[9] = ay * az * k - ax * s; t[10] = az * az * k + c; t[15] = 1;
        mul(t);
    }
    public void frustumxi(int l, int r, int b, int t, int n, int f) {
        if (!ALLF) { ifrus(curi(), l, r, b, t, n, f); return; }
        float fl = l / 65536f, fr = r / 65536f, fb = b / 65536f, ft = t / 65536f, fn = n / 65536f, ff = f / 65536f;
        if (fr == fl || ft == fb || ff == fn) return;
        float[] m = new float[16];
        m[0] = 2 * fn / (fr - fl); m[5] = 2 * fn / (ft - fb);
        m[8] = (fr + fl) / (fr - fl); m[9] = (ft + fb) / (ft - fb); m[10] = -(ff + fn) / (ff - fn); m[11] = -1;
        m[14] = -2 * ff * fn / (ff - fn);
        mul(m);
    }

    public void drawArrays(int mode, int first, int count) {
        if (!vArr || vp == null || mode != 4 || count <= 0) return;
        draw(null, first, count);
    }
    public void drawElementsub(int mode, int count, byte[] indices) {
        if (!vArr || vp == null || mode != 4 || indices == null || count <= 0) return;
        if (count > indices.length) count = indices.length;
        draw(indices, 0, count);
    }

    private static native void drawtrisi(int[] col, int[] dep, int[] cfg, byte[] vp, byte[] tp, byte[] idx, int[] mv, int[] pr, int[] tex);
    private static native void drawtris(int[] col, int[] dep, int[] cfg, byte[] vp, byte[] tp, byte[] idx, float[] mv, float[] pr, int[] tex);
    private final int[] dcfg = new int[16];
    private void draw(byte[] idx, int first, int count) {
        if (col == null) return;
        boolean useTex = tex2d && tArr && tp != null && bound != null;
        int[] c = dcfg;
        c[0] = w; c[1] = h; c[2] = vSize; c[3] = vStride != 0 ? vStride : vSize; c[4] = tStride != 0 ? tStride : tSize; c[5] = count;
        c[6] = (cull ? 1 : 0) | (cullMode == 1029 ? 2 : 0) | (useTex ? 4 : 0) | (depthTest ? 8 : 0);
        c[7] = useTex ? bound.w : 0; c[8] = useTex ? bound.h : 0; c[9] = curColor; c[10] = vx; c[11] = vy; c[12] = vw; c[13] = vh; c[14] = first;
        if (ALLF) drawtris(col, dep, c, vp, useTex ? tp : null, idx, mvStack[mvTop], prStack[prTop], useTex ? bound.argb : null);
        else drawtrisi(col, dep, c, vp, useTex ? tp : null, idx, imv[mvTop], ipr[prTop], useTex ? bound.argb : null);
    }
    private static int modulate(int t, int c) {
        int r = ((t >> 16 & 255) * (c >> 16 & 255)) / 255, g = ((t >> 8 & 255) * (c >> 8 & 255)) / 255, b = ((t & 255) * (c & 255)) / 255;
        return (r << 16) | (g << 8) | b;
    }

    public void blit(Graphics g, int x, int y, int bw, int bh) {
        if (col == null) return;
        if (bw > w) bw = w; if (bh > h) bh = h;
        g.drawRGB(col, 0, w, x, y, bw, bh, false);
    }
}
