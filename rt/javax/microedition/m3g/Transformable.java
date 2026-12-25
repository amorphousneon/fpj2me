package javax.microedition.m3g;
public abstract class Transformable extends Object3D {
    float tx, ty, tz, sx = 1f, sy = 1f, sz = 1f, oa, ox, oy, oz = 1f; Transform tr = new Transform(); boolean hasTr;
    int ver; Transform wt; int wpid = -1, wver = -1, wid;
    public void setTranslation(float x, float y, float z) { ver++; tx = x; ty = y; tz = z; }
    public void translate(float x, float y, float z) { ver++; tx += x; ty += y; tz += z; }
    public void setScale(float x, float y, float z) { ver++; sx = x; sy = y; sz = z; }
    public void scale(float x, float y, float z) { ver++; sx *= x; sy *= y; sz *= z; }
    public void setOrientation(float angle, float ax, float ay, float az) {
        if (angle != 0f && ax == 0f && ay == 0f && az == 0f) throw new IllegalArgumentException();
        ver++; oa = angle; ox = ax; oy = ay; oz = az;
    }
    public void preRotate(float angle, float ax, float ay, float az) { ver++; Transform t = new Transform(); t.postRotate(angle, ax, ay, az); Transform c = new Transform(); c.postRotate(oa, ox, oy, oz); t.postMultiply(c); extract(t); }
    public void postRotate(float angle, float ax, float ay, float az) { ver++; Transform c = new Transform(); c.postRotate(oa, ox, oy, oz); c.postRotate(angle, ax, ay, az); extract(c); }
    // convert a rotation matrix back to angle/axis
    private void extract(Transform t) {
        float[] m = t.m; double w, x, y, z, s, tr = m[0] + m[5] + m[10];
        if (tr > 0) { s = Math.sqrt(tr + 1.0) * 2; w = s / 4; x = (m[9] - m[6]) / s; y = (m[2] - m[8]) / s; z = (m[4] - m[1]) / s; }
        else if (m[0] > m[5] && m[0] > m[10]) { s = Math.sqrt(1.0 + m[0] - m[5] - m[10]) * 2; w = (m[9] - m[6]) / s; x = s / 4; y = (m[1] + m[4]) / s; z = (m[2] + m[8]) / s; }
        else if (m[5] > m[10]) { s = Math.sqrt(1.0 + m[5] - m[0] - m[10]) * 2; w = (m[2] - m[8]) / s; x = (m[1] + m[4]) / s; y = s / 4; z = (m[6] + m[9]) / s; }
        else { s = Math.sqrt(1.0 + m[10] - m[0] - m[5]) * 2; w = (m[4] - m[1]) / s; x = (m[2] + m[8]) / s; y = (m[6] + m[9]) / s; z = s / 4; }
        double l = Math.sqrt(w * w + x * x + y * y + z * z); w /= l; x /= l; y /= l; z /= l;
        if (w < 0) { w = -w; x = -x; y = -y; z = -z; }
        if (w > 1) w = 1;
        double sn = Math.sqrt(x * x + y * y + z * z);
        if (sn < 1e-9) { oa = 0f; ox = 0f; oy = 0f; oz = 1f; return; }
        oa = (float) (2 * Math.acos(w) * 180.0 / 3.14159265358979); ox = (float) (x / sn); oy = (float) (y / sn); oz = (float) (z / sn);
    }
    void applyAnim(int prop, float[] v, float w) {
        ver++;
        if (prop == AnimationTrack.TRANSLATION && v.length >= 3) { tx = v[0]; ty = v[1]; tz = v[2]; }
        else if (prop == AnimationTrack.SCALE) { if (v.length >= 3) { sx = v[0]; sy = v[1]; sz = v[2]; } else { sx = sy = sz = v[0]; } }
        else if (prop == AnimationTrack.ORIENTATION && v.length >= 4) {
            double l = Math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]); if (l == 0) return;
            double qw = v[3] / l; if (qw > 1) qw = 1; if (qw < -1) qw = -1; double a = 2 * Math.acos(qw), s = Math.sqrt(1 - qw * qw);
            if (s < 1e-6) { oa = 0f; ox = 0f; oy = 0f; oz = 1f; } else { oa = (float) (a * 180.0 / 3.14159265358979); ox = (float) (v[0] / l / s); oy = (float) (v[1] / l / s); oz = (float) (v[2] / l / s); }
        } else super.applyAnim(prop, v, w);
    }
    public void setTransform(Transform t) { ver++; if (t == null) { tr.setIdentity(); hasTr = false; } else { tr.set(t); hasTr = true; } }
    public void getTransform(Transform t) { if (t == null) throw new NullPointerException(); t.set(tr); }
    private float[] rotM; private float rca, rcx, rcy, rcz;
    /** t = t * T * R * S * M, skipping identity parts; rotation matrix cached. */
    void applyLocal(Transform t) {
        if (tx != 0f || ty != 0f || tz != 0f) t.postTranslate(tx, ty, tz);
        if (oa != 0f) {
            if (rotM == null || rca != oa || rcx != ox || rcy != oy || rcz != oz) {
                Transform r = new Transform(); r.postRotate(oa, ox, oy, oz); rotM = r.m; rca = oa; rcx = ox; rcy = oy; rcz = oz;
            }
            t.postAff(rotM);
        }
        if (sx != 1f || sy != 1f || sz != 1f) t.postScale(sx, sy, sz);
        if (hasTr) t.postMat(tr.m);
    }
    public void getCompositeTransform(Transform out) {
        if (out == null) throw new NullPointerException();
        out.setIdentity(); out.postTranslate(tx, ty, tz); out.postRotate(oa, ox, oy, oz); out.postScale(sx, sy, sz); out.postMultiply(tr);
    }
    public void getTranslation(float[] a) { a[0] = tx; a[1] = ty; a[2] = tz; }
    public void getScale(float[] a) { a[0] = sx; a[1] = sy; a[2] = sz; }
    public void getOrientation(float[] a) { a[0] = oa; a[1] = ox; a[2] = oy; a[3] = oz; }
}
