package javax.microedition.m3g;
public class Transform {
    float[] m = new float[16];   // row-major
    public Transform() { setIdentity(); }
    public Transform(Transform t) { set(t); }
    public void setIdentity() { for (int i = 0; i < 16; i++) m[i] = 0f; m[0] = m[5] = m[10] = m[15] = 1f; }
    public void set(Transform t) { if (t == null) throw new NullPointerException(); System.arraycopy(t.m, 0, m, 0, 16); }
    public void set(float[] a) { if (a == null) throw new NullPointerException(); if (a.length < 16) throw new IllegalArgumentException(); System.arraycopy(a, 0, m, 0, 16); }
    public void get(float[] a) { if (a == null) throw new NullPointerException(); if (a.length < 16) throw new IllegalArgumentException(); System.arraycopy(m, 0, a, 0, 16); }
    public void transpose() { float t; for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) { t = m[i * 4 + j]; m[i * 4 + j] = m[j * 4 + i]; m[j * 4 + i] = t; } }
    public void invert() {
        float[] a = m;
        if (a[12] == 0f && a[13] == 0f && a[14] == 0f && a[15] == 1f) {
            float m0 = a[0], m1 = a[1], m2 = a[2], m4 = a[4], m5 = a[5], m6 = a[6], m8 = a[8], m9 = a[9], m10 = a[10];
            float c0 = m5 * m10 - m6 * m9, c1 = m6 * m8 - m4 * m10, c2 = m4 * m9 - m5 * m8;
            float det = m0 * c0 + m1 * c1 + m2 * c2;
            if (det > -1e-12f && det < 1e-12f) throw new ArithmeticException();
            float id = 1f / det;
            float i0 = c0 * id, i1 = (m2 * m9 - m1 * m10) * id, i2 = (m1 * m6 - m2 * m5) * id;
            float i4 = c1 * id, i5 = (m0 * m10 - m2 * m8) * id, i6 = (m2 * m4 - m0 * m6) * id;
            float i8 = c2 * id, i9 = (m1 * m8 - m0 * m9) * id, i10 = (m0 * m5 - m1 * m4) * id;
            float t0 = a[3], t1 = a[7], t2 = a[11];
            a[0] = i0; a[1] = i1; a[2] = i2; a[3] = -(i0 * t0 + i1 * t1 + i2 * t2);
            a[4] = i4; a[5] = i5; a[6] = i6; a[7] = -(i4 * t0 + i5 * t1 + i6 * t2);
            a[8] = i8; a[9] = i9; a[10] = i10; a[11] = -(i8 * t0 + i9 * t1 + i10 * t2);
            return;
        }
        double[] b = new double[32];
        for (int i = 0; i < 4; i++) { for (int j = 0; j < 4; j++) { b[i * 8 + j] = a[i * 4 + j]; b[i * 8 + 4 + j] = i == j ? 1.0 : 0.0; } }
        for (int c = 0; c < 4; c++) {
            int p = c; double best = Math.abs(b[c * 8 + c]);
            for (int r = c + 1; r < 4; r++) { double v = Math.abs(b[r * 8 + c]); if (v > best) { best = v; p = r; } }
            if (best < 1e-12) throw new ArithmeticException();
            if (p != c) for (int j = 0; j < 8; j++) { double t = b[c * 8 + j]; b[c * 8 + j] = b[p * 8 + j]; b[p * 8 + j] = t; }
            double d = 1.0 / b[c * 8 + c];
            for (int j = 0; j < 8; j++) b[c * 8 + j] *= d;
            for (int r = 0; r < 4; r++) if (r != c) { double f = b[r * 8 + c]; if (f != 0.0) for (int j = 0; j < 8; j++) b[r * 8 + j] -= f * b[c * 8 + j]; }
        }
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) a[i * 4 + j] = (float) b[i * 8 + 4 + j];
    }
    public void postMultiply(Transform t) {
        if (t == null) throw new NullPointerException();
        postMat(t.m);
    }
    /** post-multiply by an affine matrix b (last row 0 0 0 1); this must be affine too */
    void postAff(float[] b) { N3.aff(m, b); }
    void postMat(float[] b) { N3.mul(m, b); }
    public void postScale(float sx, float sy, float sz) { N3.scale(m, sx, sy, sz); }
    public void postTranslate(float tx, float ty, float tz) { N3.transl(m, tx, ty, tz); }
    public void postRotate(float angle, float ax, float ay, float az) {
        if (N3.rot(m, angle, ax, ay, az) != 0) { if (angle == 0f) return; throw new IllegalArgumentException(); }
    }
    public void postRotateQuat(float qx, float qy, float qz, float qw) {
        double l = Math.sqrt((double) (qx * qx + qy * qy + qz * qz + qw * qw));
        if (l == 0.0) throw new IllegalArgumentException();
        double x = qx / l, y = qy / l, z = qz / l, w = qw / l;
        float[] R = new float[16];
        R[0] = (float) (1 - 2 * (y * y + z * z)); R[1] = (float) (2 * (x * y - z * w)); R[2] = (float) (2 * (x * z + y * w));
        R[4] = (float) (2 * (x * y + z * w)); R[5] = (float) (1 - 2 * (x * x + z * z)); R[6] = (float) (2 * (y * z - x * w));
        R[8] = (float) (2 * (x * z - y * w)); R[9] = (float) (2 * (y * z + x * w)); R[10] = (float) (1 - 2 * (x * x + y * y)); R[15] = 1f;
        Transform T = new Transform(); T.m = R; postMultiply(T);
    }
    public void transform(float[] v) {
        if (v == null) throw new NullPointerException();
        if (v.length % 4 != 0) throw new IllegalArgumentException();
        for (int k = 0; k + 3 < v.length; k += 4) {
            float x = v[k], y = v[k + 1], z = v[k + 2], w = v[k + 3];
            v[k] = m[0] * x + m[1] * y + m[2] * z + m[3] * w;
            v[k + 1] = m[4] * x + m[5] * y + m[6] * z + m[7] * w;
            v[k + 2] = m[8] * x + m[9] * y + m[10] * z + m[11] * w;
            v[k + 3] = m[12] * x + m[13] * y + m[14] * z + m[15] * w;
        }
    }
    public void transform(VertexArray in, float[] out, boolean w) {
        if (in == null || out == null) throw new NullPointerException();
        int n = in.getVertexCount(), nc = in.getComponentCount();
        if (nc < 3 || out.length < n * 4) throw new IllegalArgumentException();
        short[] s = new short[nc]; 
        for (int i = 0; i < n; i++) {
            in.getComp(i, s);
            float x = s[0], y = s[1], z = s[2], ww = w ? 1f : 0f;
            out[i * 4] = m[0] * x + m[1] * y + m[2] * z + m[3] * ww;
            out[i * 4 + 1] = m[4] * x + m[5] * y + m[6] * z + m[7] * ww;
            out[i * 4 + 2] = m[8] * x + m[9] * y + m[10] * z + m[11] * ww;
            out[i * 4 + 3] = m[12] * x + m[13] * y + m[14] * z + m[15] * ww;
        }
    }
}
