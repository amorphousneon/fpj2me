package javax.microedition.m3g;
public class KeyframeSequence extends Object3D {
    public static final int CONSTANT = 192, LOOP = 193, LINEAR = 176, SLERP = 177, SPLINE = 178, SQUAD = 179, STEP = 180;
    int n, nc, interp, repeat = CONSTANT, duration, vf, vl; int[] times; float[][] vals;
    public KeyframeSequence(int numKeyframes, int numComponents, int interpolation) {
        if (numKeyframes < 1 || numComponents < 1 || interpolation < 176 || interpolation > 180) throw new IllegalArgumentException();
        n = numKeyframes; nc = numComponents; interp = interpolation; times = new int[n]; vals = new float[n][nc]; vl = n - 1;
    }
    public void setKeyframe(int i, int time, float[] v) { if (v == null) throw new NullPointerException(); if (i < 0 || i >= n) throw new IndexOutOfBoundsException(); times[i] = time; System.arraycopy(v, 0, vals[i], 0, nc); fv = null; }
    public int getKeyframe(int i, float[] v) { if (v != null) System.arraycopy(vals[i], 0, v, 0, nc); return times[i]; }
    public void setValidRange(int f, int l) { vf = f; vl = l; }
    public int getValidRangeFirst() { return vf; } public int getValidRangeLast() { return vl; }
    public void setDuration(int d) { duration = d; } public int getDuration() { return duration; }
    public void setRepeatMode(int m) { repeat = m; } public int getRepeatMode() { return repeat; }
    public int getInterpolationType() { return interp; } public int getComponentCount() { return nc; } public int getKeyframeCount() { return n; }
    private float[] fv;   // vals flattened (n * nc) for the native sampler
    float[] sample(float t) {
        if (duration <= 0) return null;
        int a = vf, b = vl; if (a > b) return null;
        if (a < 0 || b >= n) throw new ArrayIndexOutOfBoundsException();
        float[] f = fv;
        if (f == null) { f = new float[n * nc]; for (int i = 0; i < n; i++) System.arraycopy(vals[i], 0, f, i * nc, nc); fv = f; }
        float[] out = new float[nc];
        N3.kfs(times, f, out, nc, interp, repeat, duration, a, b, t);
        return out;
    }
}
