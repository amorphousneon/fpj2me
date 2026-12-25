package javax.microedition.m3g;
public class VertexBuffer extends Object3D {
    VertexArray pos, nrm, col; float scale = 1f; float[] bias = new float[3];
    VertexArray[] tc = new VertexArray[1]; float[] tcScale = new float[1]; float[][] tcBias = new float[1][3];
    int defCol = 0xffffffff;
    public VertexBuffer() {}
    public int getVertexCount() { return pos == null ? 0 : pos.getVertexCount(); }
    public void setPositions(VertexArray a, float s, float[] b) {
        if (a != null) {
            if (a.getComponentCount() != 3) throw new IllegalArgumentException();
            if (pos != null && pos.getVertexCount() != a.getVertexCount() || (pos == null && (nrm != null && nrm.getVertexCount() != a.getVertexCount() || col != null && col.getVertexCount() != a.getVertexCount()))) throw new IllegalArgumentException();
            if (b != null && b.length < 3) throw new IllegalArgumentException();
        }
        pos = a; scale = s; if (b != null) { bias[0] = b[0]; bias[1] = b[1]; bias[2] = b[2]; } else { bias[0] = bias[1] = bias[2] = 0f; }
    }
    public void setTexCoords(int i, VertexArray a, float s, float[] b) {
        if (i < 0 || i >= 1) { if (i < 0 || i >= 4) throw new IndexOutOfBoundsException(); }
        if (i >= tc.length) { VertexArray[] t = new VertexArray[4]; float[] ts = new float[4]; float[][] tb = new float[4][3]; for (int k = 0; k < tc.length; k++) { t[k] = tc[k]; ts[k] = tcScale[k]; tb[k] = tcBias[k]; } tc = t; tcScale = ts; tcBias = tb; }
        if (a != null && (a.getComponentCount() < 2 || a.getComponentCount() > 3)) throw new IllegalArgumentException();
        tc[i] = a; tcScale[i] = s; if (b != null) { tcBias[i][0] = b[0]; tcBias[i][1] = b[1]; tcBias[i][2] = b.length > 2 ? b[2] : 0f; } else { tcBias[i][0] = tcBias[i][1] = tcBias[i][2] = 0f; }
    }
    public void setNormals(VertexArray a) { if (a != null && a.getComponentCount() != 3) throw new IllegalArgumentException(); nrm = a; }
    public void setColors(VertexArray a) {
        if (a != null && (a.getComponentType() != 1 || a.getComponentCount() < 3 || a.getComponentCount() > 4)) throw new IllegalArgumentException();
        col = a;
    }
    public VertexArray getPositions(float[] sb) { if (sb != null) { sb[0] = scale; sb[1] = bias[0]; sb[2] = bias[1]; sb[3] = bias[2]; } return pos; }
    public VertexArray getTexCoords(int i, float[] sb) { if (i < 0 || i >= 4) throw new IndexOutOfBoundsException(); if (i >= tc.length) return null; if (sb != null) { sb[0] = tcScale[i]; sb[1] = tcBias[i][0]; sb[2] = tcBias[i][1]; sb[3] = tcBias[i][2]; } return tc[i]; }
    public VertexArray getNormals() { return nrm; }
    public VertexArray getColors() { return col; }
    public void setDefaultColor(int argb) { defCol = argb; }
    public int getDefaultColor() { return defCol; }
}
