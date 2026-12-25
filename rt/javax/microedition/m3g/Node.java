package javax.microedition.m3g;
public abstract class Node extends Transformable {
    public static final int NONE = 144, ORIGIN = 145, X_AXIS = 146, Y_AXIS = 147, Z_AXIS = 148;
    Node parent; boolean renderingEnable = true, pickingEnable = true; float alphaFactor = 1f; int scope = -1;
    void applyAnim(int prop, float[] v, float w) {
        if (prop == AnimationTrack.ALPHA) { float a = v[0]; alphaFactor = a < 0f ? 0f : a > 1f ? 1f : a; }
        else if (prop == AnimationTrack.VISIBILITY) renderingEnable = v[0] >= 0.5f;
        else if (prop == AnimationTrack.PICKABILITY) pickingEnable = v[0] >= 0.5f;
        else super.applyAnim(prop, v, w);
    }
    public Node getParent() { return parent; }
    public void setRenderingEnable(boolean b) { renderingEnable = b; }
    public boolean isRenderingEnabled() { return renderingEnable; }
    public void setPickingEnable(boolean b) { pickingEnable = b; }
    public boolean isPickingEnabled() { return pickingEnable; }
    public void setAlphaFactor(float f) { if (f < 0f || f > 1f) throw new IllegalArgumentException(); alphaFactor = f; }
    public float getAlphaFactor() { return alphaFactor; }
    public void setScope(int s) { scope = s; }
    public int getScope() { return scope; }
    public boolean getTransformTo(Node target, Transform t) {
        if (target == null || t == null) throw new NullPointerException();
        Transform a = new Transform(); toRoot(this, a);
        Transform b = new Transform(); toRoot(target, b);
        try { b.invert(); } catch (ArithmeticException e) { return false; }
        b.postMultiply(a); t.set(b); return true;
    }
    static void toRoot(Node n, Transform out) {
        out.setIdentity();
        int d = 0; for (Node p = n; p != null; p = p.parent) d++;
        Node[] path = new Node[d]; int i = 0; for (Node p = n; p != null; p = p.parent) path[i++] = p;
        for (i = d - 1; i >= 0; i--) path[i].applyLocal(out);
    }
}
