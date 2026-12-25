package javax.microedition.m3g;
public class CompositingMode extends Object3D {
    public static final int ALPHA = 64, ALPHA_ADD = 65, MODULATE = 66, MODULATE_X2 = 67, REPLACE = 68;
    int blending = REPLACE; float thr; boolean dt = true, dw = true, cw = true, aw = true; float dfac, dunits;
    public Object3D duplicate() { CompositingMode c = new CompositingMode(); c.copyBase(this); c.blending = blending; c.thr = thr; c.dt = dt; c.dw = dw; c.cw = cw; c.aw = aw; c.dfac = dfac; c.dunits = dunits; return c; }
    void applyAnim(int p, float[] v, float w) { super.applyAnim(p, v, w); }
    public void setBlending(int m) { if (m < 64 || m > 68) throw new IllegalArgumentException(); blending = m; }
    public int getBlending() { return blending; }
    public void setAlphaThreshold(float t) { if (t < 0f || t > 1f) throw new IllegalArgumentException(); thr = t; }
    public float getAlphaThreshold() { return thr; }
    public void setDepthTestEnable(boolean b) { dt = b; }
    public boolean isDepthTestEnabled() { return dt; }
    public void setDepthWriteEnable(boolean b) { dw = b; }
    public boolean isDepthWriteEnabled() { return dw; }
    public void setColorWriteEnable(boolean b) { cw = b; }
    public boolean isColorWriteEnabled() { return cw; }
    public void setAlphaWriteEnable(boolean b) { aw = b; }
    public boolean isAlphaWriteEnabled() { return aw; }
    public void setDepthOffset(float f, float u) { dfac = f; dunits = u; }
    public float getDepthOffsetFactor() { return dfac; }
    public float getDepthOffsetUnits() { return dunits; }
}
