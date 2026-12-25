package javax.microedition.m3g;
import java.util.Hashtable;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.M3GBridge;
public final class Graphics3D {
    public static final int ANTIALIAS = 2, DITHER = 4, TRUE_COLOR = 8, OVERWRITE = 16, LIGHT = 0;
    static Graphics3D inst;
    static final int LRD = N3.opt(0);   // speed option m3g_res_div (0 = off)
    boolean lowres; Graphics g; short[] pix, depth; int stride, ox, oy, cx0, cy0, cx1, cy1, vx, vy, vw, vh, tw, th; boolean depthOn, vpSet;
    Camera cam; Transform camT = new Transform(), pv = new Transform(); boolean haveCam;
    float dnear = 0f, dfar = 1f;
    static final int[] cfg = new int[40]; static final float[] fl = new float[48];
    Graphics3D() {}
    public static Graphics3D getInstance() { if (inst == null) inst = new Graphics3D(); return inst; }
    public void bindTarget(Object target) { bindTarget(target, true, 0); }
    public void bindTarget(Object target, boolean depthBuffer, int hints) {
        if (target == null) throw new NullPointerException();
        if (g != null) throw new IllegalStateException();
        if (!(target instanceof Graphics)) throw new IllegalArgumentException();
        g = (Graphics) target; pix = M3GBridge.pix(g); stride = M3GBridge.stride(g); th = M3GBridge.height(g); tw = stride;
        ox = M3GBridge.tx(g); oy = M3GBridge.ty(g);
        cx0 = M3GBridge.clipX0(g); cy0 = M3GBridge.clipY0(g); cx1 = M3GBridge.clipX1(g); cy1 = M3GBridge.clipY1(g);
        depthOn = depthBuffer;
        lowres = LRD > 1 && N3.lrbind(pix, stride, th, cx0, cy0, cx1, cy1) != 0;
        if (depthBuffer) { int dl = lowres ? 1 : tw * th; if (depth == null || depth.length != dl) depth = new short[dl]; }
        if (!vpSet) { vx = 0; vy = 0; vw = cx1 - cx0; vh = cy1 - cy0; vx = cx0 - ox; vy = cy0 - oy; }
    }
    public void releaseTarget() { if (lowres) { N3.lrrelease(); lowres = false; } g = null; pix = null; }
    public Object getTarget() { return g; }
    public boolean hasDepthBuffer() { return depthOn; }
    public void setViewport(int x, int y, int w, int h) {
        if (w <= 0 || h <= 0 || w > 1024 || h > 1024) throw new IllegalArgumentException();
        vx = x; vy = y; vw = w; vh = h; vpSet = true;
    }
    public int getViewportX() { return vx; } public int getViewportY() { return vy; }
    public int getViewportWidth() { return vw; } public int getViewportHeight() { return vh; }
    public void setDepthRange(float n, float f) { dnear = n; dfar = f; idn = (int) (n * 65535f); idf = (int) (f * 65535f); }
    private int idn = 0, idf = 65535;
    public float getDepthRangeNear() { return dnear; } public float getDepthRangeFar() { return dfar; }
    public void setCamera(Camera c, Transform t) {
        if (c == null) { cam = null; haveCam = false; return; }
        cam = c; camT.setIdentity(); if (t != null) camT.set(t);
        Transform v = new Transform(camT); v.invert();
        pv.set(c.proj); pv.postMultiply(v); camInv.set(v); haveCam = true;
    }
    public Camera getCamera() { return cam; }
    public int getHints() { return 0; }
    public static Hashtable getProperties() {
        Hashtable h = new Hashtable();
        h.put("supportAntialiasing", Boolean.FALSE); h.put("supportTrueColor", Boolean.FALSE); h.put("supportDithering", Boolean.FALSE);
        h.put("supportMipmapping", Boolean.FALSE); h.put("supportPerspectiveCorrection", Boolean.TRUE); h.put("supportLocalCameraLighting", Boolean.FALSE);
        h.put("maxLights", new Integer(8)); h.put("maxViewportWidth", new Integer(1024)); h.put("maxViewportHeight", new Integer(1024));
        h.put("maxViewportDimension", new Integer(1024)); h.put("maxTextureDimension", new Integer(1024)); h.put("maxSpriteCropDimension", new Integer(1024));
        h.put("maxTransformsPerVertex", new Integer(4)); h.put("numTextureUnits", new Integer(1));
        return h;
    }
    public void clear(Background b) {
        if (g == null) throw new IllegalStateException();
        int col = 0, cc = 1, dc = 1;
        if (b != null) { col = b.color; cc = b.cc ? 1 : 0; dc = b.dc ? 1 : 0; }
        int x0 = Math.max(cx0, ox + vx), y0 = Math.max(cy0, oy + vy), x1 = Math.min(cx1, ox + vx + vw), y1 = Math.min(cy1, oy + vy + vh);
        if (x1 <= x0 || y1 <= y0) return;
        N3.clear(pix, depthOn ? depth : null, stride, x0, y0, x1, y1, col, cc, dc);
        if (b != null && b.img != null && cc != 0) {
            Image2D im = b.img; int ix = b.cx, iy = b.cy, iw = b.cw == 0 ? im.w : b.cw, ih = b.ch == 0 ? im.h : b.ch;
            N3.bg(pix, stride, x0, y0, x1, y1, ox + vx, oy + vy, vw, vh, im.px(), im.alp(), im.w, im.h, ix, iy, iw, ih, b.mx == Background.REPEAT ? 1 : 0, b.my == Background.REPEAT ? 1 : 0);
        }
    }
    public void render(VertexBuffer vb, IndexBuffer ib, Appearance ap, Transform t) { render(vb, ib, ap, t, -1); }
    public void render(VertexBuffer vb, IndexBuffer ib, Appearance ap, Transform t, int scope) {
        if (g == null) throw new IllegalStateException();
        if (vb == null || ib == null || ap == null) throw new NullPointerException();
        if (!haveCam) throw new IllegalStateException();
        if (vb.pos == null) throw new IllegalStateException();
        int[] c = cfg; float[] f = fl;
        int x0 = Math.max(cx0, ox + vx), y0 = Math.max(cy0, oy + vy), x1 = Math.min(cx1, ox + vx + vw), y1 = Math.min(cy1, oy + vy + vh);
        if (x1 <= x0 || y1 <= y0) return;
        c[0] = stride; c[1] = x0; c[2] = y0; c[3] = x1; c[4] = y1; c[5] = ox + vx; c[6] = oy + vy; c[7] = vw; c[8] = vh;
        c[9] = vb.pos.n; c[10] = vb.pos.nc; c[11] = vb.col == null ? 0 : vb.col.nc; c[12] = 0;
        CompositingMode cm = ap.comp; PolygonMode pm = ap.poly;
        c[13] = cm == null ? CompositingMode.REPLACE : cm.blending; c[14] = cm == null ? 0 : (int) (cm.thr * 255f + 0.5f);
        c[15] = (cm == null || cm.dt) && depthOn ? 1 : 0; c[16] = (cm == null || cm.dw) && depthOn ? 1 : 0; c[17] = cm == null || cm.cw ? 1 : 0;
        c[18] = pm == null ? 0 : pm.cull - PolygonMode.CULL_BACK; c[19] = pm == null ? 0 : pm.wind - PolygonMode.WINDING_CCW;
        c[20] = 1; c[21] = -1; c[22] = 0; c[23] = 0; c[24] = 0; c[25] = 0; c[26] = vb.defCol;
        c[27] = idn; c[28] = idf;
        Texture2D tx = ap.tex[0];
        int tci = 0; Texture2D mk = null;
        c[31] = 0; c[32] = 0; c[33] = 0; c[34] = 0; c[35] = 0;
        /* two texture units: unit 0 = ALPHA mask (blend), unit 1 = colour texture: the mask only scales the alpha (terrain layers) */
        if (tx != null && ap.tex[1] != null && tx.img.fmt == Image2D.ALPHA && ap.tex[1].img.fmt != Image2D.ALPHA && vb.tc.length > 1 && vb.tc[1] != null && vb.tc[0] != null
                && vb.tc[0].s == vb.tc[1].s && vb.tc[0].b == vb.tc[1].b && vb.tcScale[1] != 0f && tx.img.alp() != null) {
            mk = tx; tx = ap.tex[1]; tci = 1;
        }
        VertexArray tc = vb.tc.length > tci ? vb.tc[tci] : null;
        short[] tp = null; byte[] ta = null; short[] tpix = null; byte[] tal = null;
        if (tx != null && tc != null) {
            c[21] = tx.blend; c[22] = tx.img.w; c[23] = tx.img.h; c[24] = tx.wrapS == Texture2D.WRAP_CLAMP ? 1 : 0; c[25] = tx.wrapT == Texture2D.WRAP_CLAMP ? 1 : 0;
            c[12] = tc.nc; tp = tc.s; ta = tc.b; tpix = tx.img.px(); tal = tx.img.alp(); c[29] = tx.bc;
            f[36] = vb.tcScale[tci]; f[37] = vb.tcBias[tci][0]; f[38] = vb.tcBias[tci][1];
            if (mk != null) {
                int n = tx.img.w * tx.img.h, mn = mk.img.w * mk.img.h;
                if (tx.comb == null || tx.combMask != mk.img || tx.comb.length != n + mn) {
                    byte[] cb = new byte[n + mn];
                    if (tx.img.alp() != null) System.arraycopy(tx.img.alp(), 0, cb, 0, n); else for (int i = 0; i < n; i++) cb[i] = (byte) 255;
                    System.arraycopy(mk.img.alp(), 0, cb, n, mn);
                    tx.comb = cb; tx.combMask = mk.img;
                }
                tal = tx.comb;
                float k = vb.tcScale[0] / vb.tcScale[1];
                c[31] = mk.img.w; c[32] = mk.img.h; c[33] = (int) (k * mk.img.w / tx.img.w * 65536f); c[34] = (int) (k * mk.img.h / tx.img.h * 65536f);
                c[35] = (mk.wrapS == Texture2D.WRAP_CLAMP ? 1 : 0) | (mk.wrapT == Texture2D.WRAP_CLAMP ? 2 : 0);
            }
            if (tx.ctver != tx.ver) {
                tx.ctver = tx.ver; tx.ctUse = tx.hasTr || tx.tx != 0f || tx.ty != 0f || tx.sx != 1f || tx.sy != 1f;
                if (tx.ctUse) { Transform ct = new Transform(); tx.getCompositeTransform(ct); float[] q = tx.ctm; q[0] = ct.m[0]; q[1] = ct.m[1]; q[2] = ct.m[3]; q[3] = ct.m[4]; q[4] = ct.m[5]; q[5] = ct.m[7]; }
            }
            if (tx.ctUse) { float[] q = tx.ctm; f[39] = q[0]; f[40] = q[1]; f[41] = q[2]; f[42] = q[3]; f[43] = q[4]; f[44] = q[5]; c[30] = 1; } else c[30] = 0;
        }
        System.arraycopy(pv.m, 0, f, 0, 16);
        if (t != null) System.arraycopy(t.m, 0, f, 16, 16); else { for (int i = 0; i < 16; i++) f[16 + i] = 0f; f[16] = f[21] = f[26] = f[31] = 1f; }
        f[32] = vb.scale; f[33] = vb.bias[0]; f[34] = vb.bias[1]; f[35] = vb.bias[2];
        N3.render(pix, depthOn ? depth : null, c, f, vb.pos.s, vb.pos.b, vb.col == null ? null : vb.col.b, tp, ta, tpix, tal, ib.idx, ib.len);
    }

    // ---------------- scene graph rendering ----------------
    private Transform camInv = new Transform();
    private static final int MAXL = 8;
    private int nl; private int[] lmode = new int[MAXL], lcol = new int[MAXL]; private float[] lint = new float[MAXL], lpos = new float[MAXL * 3], ldir = new float[MAXL * 3], latt = new float[MAXL * 3], lspot = new float[MAXL * 2];
    private int pass; private float eyex, eyey, eyez;
    private static VertexBuffer sprVB; private static IndexBuffer sprIB;
    private final float[] tmpf = new float[4]; static int dbg;

    public void render(World w) {
        if (g == null) throw new IllegalStateException();
        if (w == null) throw new NullPointerException();
        Camera c = w.cam; if (c == null) throw new IllegalStateException();
        Transform ct = new Transform();
        if (!c.getTransformTo(w, ct)) throw new IllegalStateException();
        clear(w.bg);
        setCamera(c, ct);
        eyex = ct.m[2]; eyey = ct.m[6]; eyez = ct.m[10];
        nl = 0; Transform id = new Transform(); collect(w, id, 0, true);
        for (pass = 0; pass < 2; pass++) walk(w, id, 0, true, -1);
    }
    public void render(Node n, Transform t) {
        if (g == null) throw new IllegalStateException();
        if (!haveCam) throw new IllegalStateException();
        if (n == null) throw new NullPointerException();
        if (n instanceof World || n instanceof Group || n instanceof Mesh || n instanceof Sprite3D) {
            Transform p = new Transform(); if (t != null) p.set(t);
            eyex = camT.m[2]; eyey = camT.m[6]; eyez = camT.m[10];
            int rid = ++gid; for (pass = 0; pass < 2; pass++) walk(n, p, rid, true, -1);
        }
    }
    public int addLight(Light l, Transform t) { throw new UnsupportedOperationException(); }
    public void resetLights() { nl = 0; }


    private static int gid; private int lastId;
    /** world transform of n given its parent's (cached while neither the node nor its parent changed) */
    private Transform world(Node n, Transform parent, int pid) {
        Transform w = n.wt;
        if (w != null && n.wpid == pid && n.wver == n.ver) { lastId = n.wid; return w; }
        if (w == null) { w = new Transform(); n.wt = w; }
        w.set(parent); n.applyLocal(w); n.wpid = pid; n.wver = n.ver; n.wid = ++gid; lastId = n.wid;
        return w;
    }
    private void collect(Node n, Transform parent, int pid, boolean isRoot) {
        if (!n.renderingEnable) return;
        Transform t = parent; int id = pid;
        if (!isRoot) { t = world(n, parent, pid); id = lastId; }
        if (n instanceof Light && nl < MAXL) {
            Light l = (Light) n; int i = nl++; lmode[i] = l.mode; lcol[i] = l.color; lint[i] = l.intensity;
            float[] m = t.m; lpos[i * 3] = m[3]; lpos[i * 3 + 1] = m[7]; lpos[i * 3 + 2] = m[11];
            float dx = m[2], dy = m[6], dz = m[10]; float ln = (float) Math.sqrt(dx * dx + dy * dy + dz * dz); if (ln > 0f) { dx /= ln; dy /= ln; dz /= ln; }
            ldir[i * 3] = dx; ldir[i * 3 + 1] = dy; ldir[i * 3 + 2] = dz; latt[i * 3] = l.ac; latt[i * 3 + 1] = l.al; latt[i * 3 + 2] = l.aq;
            lspot[i * 2] = (float) Math.cos(l.spotAngle * 3.14159265358979 / 180.0); lspot[i * 2 + 1] = l.spotExp;
        }
        if (n instanceof Group) { Node[] ka = ((Group) n).kidArray(); for (int i = 0; i < ka.length; i++) collect(ka[i], t, id, false); }
    }

    private void walk(Node n, Transform parent, int pid, boolean isRoot, int sc) {
        if (!n.renderingEnable || n.alphaFactor <= 0f) return;
        Transform t = parent; int id = pid;
        if (!isRoot) { t = world(n, parent, pid); id = lastId; }
        if (n instanceof Group) { Node[] ka = ((Group) n).kidArray(); for (int i = 0; i < ka.length; i++) walk(ka[i], t, id, false, sc); }
        else if (n instanceof Mesh) drawMesh((Mesh) n, t);
        else if (n instanceof Sprite3D) { if (pass == 1) drawSprite((Sprite3D) n, t); }
    }

    private void drawMesh(Mesh m, Transform t) {
        VertexBuffer v = m instanceof MorphingMesh ? ((MorphingMesh) m).getMorphed() : m.vb;
        for (int i = 0; i < m.ib.length; i++) {
            Appearance ap = m.ap[i]; if (ap == null) continue;
            boolean blended = ap.comp != null && ap.comp.blending != CompositingMode.REPLACE;
            if (blended != (pass == 1)) continue;
            VertexBuffer rv = v;
            if (ap.mat != null && v.nrm != null) rv = lit(m, v, ap.mat, t);
            render(rv, m.ib[i], ap, t, -1);
        }
    }

    private VertexBuffer lit(Mesh m, VertexBuffer v, Material mat, Transform t) {
        int n = v.pos.n; VertexBuffer o = m.litVB;
        if (o == null || o.pos != v.pos || o.col == null || o.col.n != n || o.nrm != v.nrm) {
            o = new VertexBuffer(); o.pos = v.pos; o.nrm = v.nrm; o.tc = v.tc; o.tcScale = v.tcScale; o.tcBias = v.tcBias; o.defCol = v.defCol; o.col = new VertexArray(n, 4, 1); m.litVB = o;
        }
        o.scale = v.scale; o.bias[0] = v.bias[0]; o.bias[1] = v.bias[1]; o.bias[2] = v.bias[2];
        byte[] out = o.col.b; float[] M = t.m; VertexArray pa = v.pos, na = v.nrm; short[] tmp = new short[4];
        boolean track = mat.track; VertexArray ca = v.col;
        float er = ((mat.emi >> 16) & 255) / 255f, eg = ((mat.emi >> 8) & 255) / 255f, eb = (mat.emi & 255) / 255f;
        float sr = ((mat.spe >> 16) & 255) / 255f, sg = ((mat.spe >> 8) & 255) / 255f, sb = (mat.spe & 255) / 255f;
        for (int i = 0; i < n; i++) {
            float ar, ag, ab, dr, dg, db, da;
            if (track) {
                int c; if (ca != null) { int k = i * ca.nc; c = ((ca.nc > 3 ? ca.b[k + 3] & 255 : 255) << 24) | ((ca.b[k] & 255) << 16) | ((ca.b[k + 1] & 255) << 8) | (ca.b[k + 2] & 255); } else c = v.defCol;
                dr = ((c >> 16) & 255) / 255f; dg = ((c >> 8) & 255) / 255f; db = (c & 255) / 255f; da = ((c >>> 24) & 255) / 255f; ar = dr; ag = dg; ab = db;
            } else {
                ar = ((mat.amb >> 16) & 255) / 255f; ag = ((mat.amb >> 8) & 255) / 255f; ab = (mat.amb & 255) / 255f;
                dr = ((mat.dif >> 16) & 255) / 255f; dg = ((mat.dif >> 8) & 255) / 255f; db = (mat.dif & 255) / 255f; da = ((mat.dif >>> 24) & 255) / 255f;
            }
            float r = er, gg = eg, bb = eb;
            if (nl > 0) {
                pa.getComp(i, tmp); float px = tmp[0] * v.scale + v.bias[0], py = tmp[1] * v.scale + v.bias[1], pz = tmp[2] * v.scale + v.bias[2];
                na.getComp(i, tmp); float nx0 = tmp[0], ny0 = tmp[1], nz0 = tmp[2];
                float nx = M[0] * nx0 + M[1] * ny0 + M[2] * nz0, ny = M[4] * nx0 + M[5] * ny0 + M[6] * nz0, nz = M[8] * nx0 + M[9] * ny0 + M[10] * nz0;
                float nl2 = (float) Math.sqrt(nx * nx + ny * ny + nz * nz); if (nl2 > 0f) { nx /= nl2; ny /= nl2; nz /= nl2; }
                float wx = M[0] * px + M[1] * py + M[2] * pz + M[3], wy = M[4] * px + M[5] * py + M[6] * pz + M[7], wz = M[8] * px + M[9] * py + M[10] * pz + M[11];
                for (int l = 0; l < nl; l++) {
                    float lr = ((lcol[l] >> 16) & 255) / 255f * lint[l], lg = ((lcol[l] >> 8) & 255) / 255f * lint[l], lb = (lcol[l] & 255) / 255f * lint[l];
                    int md = lmode[l];
                    if (md == Light.AMBIENT) { r += ar * lr; gg += ag * lg; bb += ab * lb; continue; }
                    float lx, ly, lz, att = 1f;
                    if (md == Light.DIRECTIONAL) { lx = -ldir[l * 3]; ly = -ldir[l * 3 + 1]; lz = -ldir[l * 3 + 2]; }
                    else {
                        lx = lpos[l * 3] - wx; ly = lpos[l * 3 + 1] - wy; lz = lpos[l * 3 + 2] - wz; float d = (float) Math.sqrt(lx * lx + ly * ly + lz * lz);
                        if (d > 0f) { lx /= d; ly /= d; lz /= d; }
                        float den = latt[l * 3] + latt[l * 3 + 1] * d + latt[l * 3 + 2] * d * d; att = den > 0f ? 1f / den : 1f;
                        if (md == Light.SPOT) { float cs = -(lx * ldir[l * 3] + ly * ldir[l * 3 + 1] + lz * ldir[l * 3 + 2]); if (cs < lspot[l * 2]) att = 0f; else if (lspot[l * 2 + 1] != 0f) att *= (float) Math.pow(cs, lspot[l * 2 + 1]); }
                        r += ar * lr * att; gg += ag * lg * att; bb += ab * lb * att;
                    }
                    float nd = nx * lx + ny * ly + nz * lz;
                    if (nd > 0f) {
                        r += dr * lr * nd * att; gg += dg * lg * nd * att; bb += db * lb * nd * att;
                        if (mat.shin > 0f) { float hx = lx + eyex, hy = ly + eyey, hz = lz + eyez, hl = (float) Math.sqrt(hx * hx + hy * hy + hz * hz); if (hl > 0f) { float nh = (nx * hx + ny * hy + nz * hz) / hl; if (nh > 0f) { float sp = (float) Math.pow(nh, mat.shin) * att; r += sr * lr * sp; gg += sg * lg * sp; bb += sb * lb * sp; } } }
                    }
                }
            }
            out[i * 4] = (byte) (r <= 0f ? 0 : r >= 1f ? 255 : (int) (r * 255f + 0.5f)); out[i * 4 + 1] = (byte) (gg <= 0f ? 0 : gg >= 1f ? 255 : (int) (gg * 255f + 0.5f)); out[i * 4 + 2] = (byte) (bb <= 0f ? 0 : bb >= 1f ? 255 : (int) (bb * 255f + 0.5f)); out[i * 4 + 3] = (byte) (da <= 0f ? 0 : da >= 1f ? 255 : (int) (da * 255f + 0.5f));
        }
        return o;
    }

    private void drawSprite(Sprite3D s, Transform t) {
        float[] M = t.m; float wx = M[3], wy = M[7], wz = M[11]; float[] ci = camInv.m;
        float vx = ci[0] * wx + ci[1] * wy + ci[2] * wz + ci[3], vy = ci[4] * wx + ci[5] * wy + ci[6] * wz + ci[7], vz = ci[8] * wx + ci[9] * wy + ci[10] * wz + ci[11];
        Camera c = cam; float p0 = c.proj.m[0], p5 = c.proj.m[5]; boolean persp = c.type != Camera.PARALLEL;
        if (persp && vz >= -c.near) return;
        float wu, hu;
        if (s.scaled) {
            float lx = (float) Math.sqrt(M[0] * M[0] + M[4] * M[4] + M[8] * M[8]), ly = (float) Math.sqrt(M[1] * M[1] + M[5] * M[5] + M[9] * M[9]);
            float mx = s.cw > s.ch ? s.cw : s.ch; wu = lx * s.cw / mx; hu = ly * s.ch / mx;
        } else {
            float d = persp ? -vz : 1f;
            wu = s.cw * 2f * d / (vw * p0); hu = s.ch * 2f * d / (vh * p5);
        }
        if (false) System.out.println("sprite scaled=" + s.scaled + " crop " + s.cw + "x" + s.ch + " img " + s.img.w + "x" + s.img.h + " wu=" + wu + " hu=" + hu + " v=" + vx + "," + vy + "," + vz + " M0=" + M[0] + " M5=" + M[5]);
        if (sprVB == null) {
            sprVB = new VertexBuffer(); VertexArray p = new VertexArray(4, 3, 2); p.set(0, 4, new short[] { -1, -1, 0, 1, -1, 0, -1, 1, 0, 1, 1, 0 }); sprVB.setPositions(p, 1f, null);
            sprVB.setTexCoords(0, new VertexArray(4, 2, 2), 1f / 4096f, null);
            sprIB = new TriangleStripArray(0, new int[] { 4 });
        }
        if (s.pimg == null) {
            int iw = s.img.w, ih = s.img.h, pw = 1, ph = 1;
            while (pw < iw) pw <<= 1; while (ph < ih) ph <<= 1;
            if (pw == iw && ph == ih) s.pimg = s.img;
            else {
                Image2D q = new Image2D(s.img.fmt, pw, ph);
                for (int y = 0; y < ih; y++) {
                    System.arraycopy(s.img.px(), y * iw, q.pix, y * pw, iw);
                    if (q.al != null && s.img.alp() != null) System.arraycopy(s.img.alp(), y * iw, q.al, y * pw, iw);
                }
                s.pimg = q;
            }
        }
        if (s.tcs == null) {
            int iw = s.pimg.w, ih = s.pimg.h;
            float u0 = (float) s.cx / iw, u1 = (float) (s.cx + s.cw) / iw, v0 = (float) s.cy / ih, v1 = (float) (s.cy + s.ch) / ih;
            short a0 = (short) (u0 * 4096f), a1 = (short) (u1 * 4096f), b0 = (short) (v0 * 4096f), b1 = (short) (v1 * 4096f);
            s.tcs = new short[] { a0, b1, a1, b1, a0, b0, a1, b0 };
        }
        sprVB.tc[0].set(0, 4, s.tcs);
        if (s.sap == null) {
            Appearance a = new Appearance(); a.comp = s.ap.comp; PolygonMode pm = new PolygonMode(); pm.cull = PolygonMode.CULL_NONE; a.poly = pm;
            Texture2D tx = Texture2D.forSprite(s.pimg); tx.blend = Texture2D.FUNC_REPLACE; tx.wrapS = Texture2D.WRAP_CLAMP; tx.wrapT = Texture2D.WRAP_CLAMP; a.tex[0] = tx; s.sap = a;
        }
        s.sap.comp = s.ap.comp;
        Transform mt = new Transform(camT); mt.postTranslate(vx, vy, vz); mt.postScale(wu * 0.5f, hu * 0.5f, 1f);
        render(sprVB, sprIB, s.sap, mt, -1);
    }
}
