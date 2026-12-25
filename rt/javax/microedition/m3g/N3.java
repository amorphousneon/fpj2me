package javax.microedition.m3g;
final class N3 {
    static native int opt(int which);
    static native int lrbind(short[] pix, int stride, int h, int cx0, int cy0, int cx1, int cy1);
    static native void lrrelease();
    static native void mul(float[] a, float[] b);
    static native void aff(float[] a, float[] b);
    static native void transl(float[] m, float x, float y, float z);
    static native void scale(float[] m, float x, float y, float z);
    static native int rot(float[] m, float angle, float x, float y, float z);
    static native void kfs(int[] times, float[] vals, float[] out, int nc, int interp, int repeat, int duration, int a, int b, float t);
    static native void clear(short[] pix, short[] depth, int stride, int x0, int y0, int x1, int y1, int argb, int cc, int dc);
    static native void bg(short[] pix, int stride, int x0, int y0, int x1, int y1, int vx, int vy, int vw, int vh, short[] ip, byte[] ia, int iw, int ih, int cx, int cy, int cw, int ch, int rx, int ry);
    static native void render(short[] pix, short[] depth, int[] cfg, float[] fl, short[] ps, byte[] pb, byte[] col, short[] ts, byte[] tb, short[] tex, byte[] texA, int[] idx, int[] strips);
}
