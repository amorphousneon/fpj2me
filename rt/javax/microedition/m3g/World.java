package javax.microedition.m3g;
public class World extends Group {
    Camera cam; Background bg;
    public World() {}
    public void setActiveCamera(Camera c) { if (c == null) throw new NullPointerException(); cam = c; }
    public Camera getActiveCamera() { return cam; }
    public void setBackground(Background b) { bg = b; }
    public Background getBackground() { return bg; }
    Object3D[] refs() { Object3D[] k = super.refs(); Object3D[] r = new Object3D[k.length + 1]; System.arraycopy(k, 0, r, 0, k.length); r[k.length] = bg; return r; }
    public Object3D duplicate() { throw new UnsupportedOperationException(); }
}
