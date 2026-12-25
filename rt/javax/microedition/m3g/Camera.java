package javax.microedition.m3g;
public class Camera extends Node {
    public static final int GENERIC = 48, PARALLEL = 49, PERSPECTIVE = 50;
    int type = GENERIC; Transform proj = new Transform(); float fovy, aspect, near, far;
    public Camera() {}
    public void setParallel(float height, float aspectRatio, float n, float f) {
        if (height <= 0f || aspectRatio <= 0f || n >= f) throw new IllegalArgumentException();
        type = PARALLEL; fovy = height; aspect = aspectRatio; near = n; far = f;
        float w = height * aspectRatio; float[] m = new float[16];
        m[0] = 2f / w; m[5] = 2f / height; m[10] = -2f / (f - n); m[11] = -(f + n) / (f - n); m[15] = 1f; proj.set(m);
    }
    public void setPerspective(float fov, float aspectRatio, float n, float f) {
        if (fov <= 0f || fov >= 180f || aspectRatio <= 0f || n <= 0f || f <= 0f) throw new IllegalArgumentException();
        type = PERSPECTIVE; fovy = fov; aspect = aspectRatio; near = n; far = f;
        float t = (float) Math.tan(fov * 3.14159265358979 / 360.0); float[] m = new float[16];
        m[0] = 1f / (t * aspectRatio); m[5] = 1f / t; m[10] = -(f + n) / (f - n); m[11] = -2f * f * n / (f - n); m[14] = -1f; proj.set(m);
    }
    public void setGeneric(Transform t) { if (t == null) throw new NullPointerException(); type = GENERIC; proj.set(t); }
    public int getProjection(Transform t) { if (t != null) t.set(proj); return type; }
    public int getProjection(float[] p) { if (p != null) { if (type == GENERIC) throw new IllegalStateException(); p[0] = fovy; p[1] = aspect; p[2] = near; p[3] = far; } return type; }
}
