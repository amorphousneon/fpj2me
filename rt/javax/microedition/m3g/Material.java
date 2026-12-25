package javax.microedition.m3g;
public class Material extends Object3D {
    public static final int AMBIENT = 1024, DIFFUSE = 2048, EMISSIVE = 4096, SPECULAR = 8192;
    int amb = 0x333333, dif = 0xffcccccc, emi = 0, spe = 0; float shin; boolean track;
    public Material() {}
    public void setColor(int target, int argb) {
        if ((target & ~(AMBIENT | DIFFUSE | EMISSIVE | SPECULAR)) != 0 || target == 0) throw new IllegalArgumentException();
        if ((target & AMBIENT) != 0) amb = argb & 0xffffff; if ((target & DIFFUSE) != 0) dif = argb; if ((target & EMISSIVE) != 0) emi = argb & 0xffffff; if ((target & SPECULAR) != 0) spe = argb & 0xffffff;
    }
    public int getColor(int target) { return target == AMBIENT ? amb : target == DIFFUSE ? dif : target == EMISSIVE ? emi : target == SPECULAR ? spe : 0; }
    public void setShininess(float s) { if (s < 0f || s > 128f) throw new IllegalArgumentException(); shin = s; }
    public float getShininess() { return shin; }
    public void setVertexColorTrackingEnable(boolean b) { track = b; }
    public boolean isVertexColorTrackingEnabled() { return track; }
    void applyAnim(int prop, float[] v, float w) {
        if (v.length < 3) return;
        int c = ((int) (v[0] * 255f + 0.5f) << 16) | ((int) (v[1] * 255f + 0.5f) << 8) | (int) (v[2] * 255f + 0.5f);
        if (prop == AnimationTrack.AMBIENT_COLOR) amb = c; else if (prop == AnimationTrack.EMISSIVE_COLOR) emi = c; else if (prop == AnimationTrack.SPECULAR_COLOR) spe = c;
        else if (prop == AnimationTrack.DIFFUSE_COLOR) dif = (dif & 0xff000000) | c;
        else if (prop == AnimationTrack.SHININESS) shin = v[0];
    }
    public Object3D duplicate() { Material m = new Material(); m.copyBase(this); m.amb = amb; m.dif = dif; m.emi = emi; m.spe = spe; m.shin = shin; m.track = track; return m; }
}
