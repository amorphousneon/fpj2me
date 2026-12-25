package javax.microedition.m3g;
public class Fog extends Object3D {
    public static final int EXPONENTIAL = 80, LINEAR = 81;
    int mode = LINEAR, color; float density = 1f, near, far = 1f;
    public Fog() {}
    public void setMode(int m) { if (m != 80 && m != 81) throw new IllegalArgumentException(); mode = m; } public int getMode() { return mode; }
    public void setColor(int rgb) { color = rgb & 0xffffff; } public int getColor() { return color; }
    public void setDensity(float d) { density = d; } public float getDensity() { return density; }
    public void setLinear(float n, float f) { near = n; far = f; } public float getNearDistance() { return near; } public float getFarDistance() { return far; }
}
