package javax.microedition.m3g;
public class PolygonMode extends Object3D {
    public static final int CULL_BACK = 160, CULL_FRONT = 161, CULL_NONE = 162, SHADE_FLAT = 164, SHADE_SMOOTH = 165, WINDING_CCW = 168, WINDING_CW = 169;
    int cull = CULL_BACK, shade = SHADE_SMOOTH, wind = WINDING_CCW; boolean twoSided, localCam, persp;
    public Object3D duplicate() { PolygonMode c = new PolygonMode(); c.copyBase(this); c.cull = cull; c.shade = shade; c.wind = wind; c.twoSided = twoSided; c.localCam = localCam; c.persp = persp; return c; }
    public void setCulling(int m) { if (m < 160 || m > 162) throw new IllegalArgumentException(); cull = m; }
    public int getCulling() { return cull; }
    public void setShading(int m) { if (m != 164 && m != 165) throw new IllegalArgumentException(); shade = m; }
    public int getShading() { return shade; }
    public void setWinding(int m) { if (m != 168 && m != 169) throw new IllegalArgumentException(); wind = m; }
    public int getWinding() { return wind; }
    public void setTwoSidedLightingEnable(boolean b) { twoSided = b; }
    public boolean isTwoSidedLightingEnabled() { return twoSided; }
    public void setLocalCameraLightingEnable(boolean b) { localCam = b; }
    public boolean isLocalCameraLightingEnabled() { return localCam; }
    public void setPerspectiveCorrectionEnable(boolean b) { persp = b; }
    public boolean isPerspectiveCorrectionEnabled() { return persp; }
}
