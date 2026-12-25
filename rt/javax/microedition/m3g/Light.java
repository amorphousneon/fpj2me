package javax.microedition.m3g;
public class Light extends Node {
    public static final int AMBIENT = 128, DIRECTIONAL = 129, OMNI = 130, SPOT = 131;
    int mode = DIRECTIONAL, color = 0xffffff; float intensity = 1f, ac = 1f, al, aq, spotAngle = 45f, spotExp;
    public Light() {}
    public void setMode(int m) { if (m < 128 || m > 131) throw new IllegalArgumentException(); mode = m; }
    public int getMode() { return mode; }
    public void setColor(int rgb) { color = rgb & 0xffffff; } public int getColor() { return color; }
    public void setIntensity(float i) { intensity = i; } public float getIntensity() { return intensity; }
    public void setAttenuation(float c, float l, float q) { ac = c; al = l; aq = q; }
    public void setSpotAngle(float a) { spotAngle = a; } public float getSpotAngle() { return spotAngle; }
    public void setSpotExponent(float e) { spotExp = e; } public float getSpotExponent() { return spotExp; }
    public Object3D duplicate() { Light l = new Light(); l.copyBase(this); l.tx = tx; l.ty = ty; l.tz = tz; l.oa = oa; l.ox = ox; l.oy = oy; l.oz = oz; l.mode = mode; l.color = color; l.intensity = intensity; l.ac = ac; l.al = al; l.aq = aq; l.spotAngle = spotAngle; l.spotExp = spotExp; return l; }
    void applyAnim(int prop, float[] v, float w) { if (prop == AnimationTrack.INTENSITY) intensity = v[0]; else if (prop == AnimationTrack.COLOR && v.length >= 3) color = ((int) (v[0] * 255f + 0.5f) << 16) | ((int) (v[1] * 255f + 0.5f) << 8) | (int) (v[2] * 255f + 0.5f); else super.applyAnim(prop, v, w); }
}
