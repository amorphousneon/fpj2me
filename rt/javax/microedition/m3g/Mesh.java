package javax.microedition.m3g;
public class Mesh extends Node {
    VertexBuffer vb; IndexBuffer[] ib; Appearance[] ap;
    VertexBuffer litVB; // cache for lit rendering
    public Mesh(VertexBuffer v, IndexBuffer[] i, Appearance[] a) {
        if (v == null || i == null) throw new NullPointerException();
        if (i.length == 0) throw new IllegalArgumentException();
        vb = v; ib = new IndexBuffer[i.length]; ap = new Appearance[i.length];
        for (int k = 0; k < i.length; k++) { if (i[k] == null) throw new NullPointerException(); ib[k] = i[k]; ap[k] = a != null && k < a.length ? a[k] : null; }
    }
    public Mesh(VertexBuffer v, IndexBuffer i, Appearance a) { this(v, new IndexBuffer[] { i }, new Appearance[] { a }); }
    public VertexBuffer getVertexBuffer() { return vb; }
    public int getSubmeshCount() { return ib.length; }
    public IndexBuffer getIndexBuffer(int i) { if (i < 0 || i >= ib.length) throw new IndexOutOfBoundsException(); return ib[i]; }
    public Appearance getAppearance(int i) { if (i < 0 || i >= ap.length) throw new IndexOutOfBoundsException(); return ap[i]; }
    public void setAppearance(int i, Appearance a) { if (i < 0 || i >= ap.length) throw new IndexOutOfBoundsException(); ap[i] = a; }
    Object3D[] refs() { Object3D[] r = new Object3D[2 + ap.length + ib.length]; r[0] = vb; for (int i = 0; i < ap.length; i++) r[1 + i] = ap[i]; for (int i = 0; i < ib.length; i++) r[1 + ap.length + i] = ib[i]; return r; }
    void copyNode(Node o) { copyBase(o); tx = o.tx; ty = o.ty; tz = o.tz; sx = o.sx; sy = o.sy; sz = o.sz; oa = o.oa; ox = o.ox; oy = o.oy; oz = o.oz; tr.set(o.tr); hasTr = o.hasTr; renderingEnable = o.renderingEnable; pickingEnable = o.pickingEnable; alphaFactor = o.alphaFactor; scope = o.scope; }
    public Object3D duplicate() { Mesh m = new Mesh(vb, ib, ap); m.copyNode(this); return m; }
}
