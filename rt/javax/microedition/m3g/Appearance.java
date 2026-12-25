package javax.microedition.m3g;
public class Appearance extends Object3D {
    CompositingMode comp; PolygonMode poly; Material mat; Fog fog; Texture2D[] tex = new Texture2D[4]; int layer;
    public Appearance() {}
    public void setCompositingMode(CompositingMode c) { comp = c; }
    public CompositingMode getCompositingMode() { return comp; }
    public void setPolygonMode(PolygonMode p) { poly = p; }
    public PolygonMode getPolygonMode() { return poly; }
    public void setTexture(int i, Texture2D t) { if (i < 0 || i >= 4) throw new IndexOutOfBoundsException(); tex[i] = t; }
    public Texture2D getTexture(int i) { if (i < 0 || i >= 4) throw new IndexOutOfBoundsException(); return tex[i]; }
    public void setMaterial(Material m) { mat = m; } public Material getMaterial() { return mat; }
    public void setFog(Fog f) { fog = f; } public Fog getFog() { return fog; }
    Object3D[] refs() { return new Object3D[] { comp, poly, mat, fog, tex[0], tex[1], tex[2], tex[3] }; }
    public Object3D duplicate() {
        Appearance a = new Appearance(); a.copyBase(this); a.layer = layer; a.fog = fog;
        a.comp = comp == null ? null : (CompositingMode) comp.duplicate(); a.poly = poly == null ? null : (PolygonMode) poly.duplicate(); a.mat = mat == null ? null : (Material) mat.duplicate();
        for (int i = 0; i < 4; i++) a.tex[i] = tex[i] == null ? null : (Texture2D) tex[i].duplicate();
        return a;
    }
    public void setLayer(int l) { layer = l; }
    public int getLayer() { return layer; }
}
