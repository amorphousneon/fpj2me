package javax.microedition.m3g;
public class MorphingMesh extends Mesh {
    VertexBuffer[] targets; float[] weights; VertexBuffer morphed; boolean dirty = true;
    public MorphingMesh(VertexBuffer base, VertexBuffer[] t, IndexBuffer[] i, Appearance[] a) {
        super(base, i, a);
        if (t == null) throw new NullPointerException();
        if (t.length == 0) throw new IllegalArgumentException();
        targets = new VertexBuffer[t.length]; weights = new float[t.length];
        for (int k = 0; k < t.length; k++) { if (t[k] == null) throw new NullPointerException(); targets[k] = t[k]; }
    }
    public MorphingMesh(VertexBuffer base, VertexBuffer[] t, IndexBuffer i, Appearance a) { this(base, t, new IndexBuffer[] { i }, new Appearance[] { a }); }
    public int getMorphTargetCount() { return targets.length; }
    public VertexBuffer getMorphTarget(int i) { return targets[i]; }
    public void setWeights(float[] w) { if (w == null) throw new NullPointerException(); if (w.length < weights.length) throw new IllegalArgumentException(); System.arraycopy(w, 0, weights, 0, weights.length); dirty = true; }
    public void getWeights(float[] w) { System.arraycopy(weights, 0, w, 0, weights.length); }
    void applyAnim(int prop, float[] v, float w) { if (prop == AnimationTrack.MORPH_WEIGHTS) { for (int i = 0; i < weights.length && i < v.length; i++) weights[i] = v[i]; dirty = true; } else super.applyAnim(prop, v, w); }
    Object3D[] refs() { Object3D[] b = super.refs(); Object3D[] r = new Object3D[b.length + targets.length]; System.arraycopy(b, 0, r, 0, b.length); System.arraycopy(targets, 0, r, b.length, targets.length); return r; }
    // morphed vertex buffer: base + sum w_i (target_i - base), re-quantised to shorts
    VertexBuffer getMorphed() {
        if (!dirty && morphed != null) return morphed;
        VertexArray bp = vb.pos; int n = bp.n; float[] out = new float[n * 3];
        short[] tmp = new short[4];
        for (int v = 0; v < n; v++) { bp.getComp(v, tmp); for (int k = 0; k < 3; k++) out[v * 3 + k] = tmp[k] * vb.scale + vb.bias[k]; }
        for (int t = 0; t < targets.length; t++) {
            float w = weights[t]; if (w == 0f) continue; VertexBuffer tb = targets[t]; VertexArray tp = tb.pos;
            for (int v = 0; v < n; v++) { tp.getComp(v, tmp); for (int k = 0; k < 3; k++) { float tv = tmp[k] * tb.scale + tb.bias[k]; float bv = bp.cs == 2 ? bp.s[v * bp.nc + k] : bp.b[v * bp.nc + k]; bv = bv * vb.scale + vb.bias[k]; out[v * 3 + k] += w * (tv - bv); } }
        }
        float[] mn = { 1e30f, 1e30f, 1e30f }, mx = { -1e30f, -1e30f, -1e30f };
        for (int v = 0; v < n; v++) for (int k = 0; k < 3; k++) { float x = out[v * 3 + k]; if (x < mn[k]) mn[k] = x; if (x > mx[k]) mx[k] = x; }
        float range = 0f; for (int k = 0; k < 3; k++) if (mx[k] - mn[k] > range) range = mx[k] - mn[k];
        float scale = range > 0f ? range / 60000f : 1f; float[] bias = new float[3]; for (int k = 0; k < 3; k++) bias[k] = (mn[k] + mx[k]) * 0.5f;
        if (morphed == null) { morphed = new VertexBuffer(); morphed.pos = new VertexArray(n, 3, 2); }
        short[] sp = morphed.pos.s; for (int v = 0; v < n; v++) for (int k = 0; k < 3; k++) sp[v * 3 + k] = (short) Math.floor((out[v * 3 + k] - bias[k]) / scale + 0.5f);
        morphed.scale = scale; morphed.bias[0] = bias[0]; morphed.bias[1] = bias[1]; morphed.bias[2] = bias[2];
        morphed.col = vb.col; morphed.tc = vb.tc; morphed.tcScale = vb.tcScale; morphed.tcBias = vb.tcBias; morphed.defCol = vb.defCol; morphed.nrm = vb.nrm;
        dirty = false; return morphed;
    }
    public Object3D duplicate() { MorphingMesh m = new MorphingMesh(vb, targets, ib, ap); m.copyNode(this); System.arraycopy(weights, 0, m.weights, 0, weights.length); return m; }
}
