package javax.microedition.m3g;
import java.io.IOException;
import java.io.InputStream;
import java.util.Vector;
import javax.microedition.lcdui.Image;
import javax.microedition.lcdui.M3GBridge;
public class Loader {
    private Loader() {}
    public static Object3D[] load(String name) throws IOException {
        try { return load1(name); }
        catch (IOException e) { System.out.println("M3G load failed: " + name + " : " + e); throw e; }
        catch (RuntimeException e) { System.out.println("M3G load failed: " + name + " : " + e); throw e; }
        catch (Error e) { System.out.println("M3G load failed: " + name + " : " + e); throw e; }
    }
    private static Object3D[] load1(String name) throws IOException {
        if (name == null) throw new NullPointerException();
        byte[] d = readRes(name);
        if (d == null) throw new IOException("resource not found: " + name);
        if (d.length < 12 || d[0] != SIG[0]) { Image im = Image.createImage(d, 0, d.length); return new Object3D[] { new Image2D(M3GBridge.alpha(im) != null ? Image2D.RGBA : Image2D.RGB, im) }; }
        return load(d, 0, baseOf(name));
    }
    public static Object3D[] load(byte[] data, int offset) throws IOException {
        if (data == null) throw new NullPointerException();
        if (offset < 0 || offset >= data.length) throw new IndexOutOfBoundsException();
        return load(data, offset, "/");
    }
    static String baseOf(String n) { int i = n.lastIndexOf('/'); return i >= 0 ? n.substring(0, i + 1) : "/"; }
    static byte[] readRes(String name) throws IOException { return Loader.class.fpResourceBytes(name); }
    static final byte[] SIG = { (byte) 0xAB, 'J', 'S', 'R', '1', '8', '4', (byte) 0xBB, 13, 10, 26, 10 };
    // little-endian reader over one object body
    static final class R {
        byte[] b; int p, end;
        R(byte[] b, int p, int end) { this.b = b; this.p = p; this.end = end; }
        int u8() { return b[p++] & 255; }
        boolean bool() { return b[p++] != 0; }
        int u16() { int v = (b[p] & 255) | ((b[p + 1] & 255) << 8); p += 2; return v; }
        int i32() { int v = (b[p] & 255) | ((b[p + 1] & 255) << 8) | ((b[p + 2] & 255) << 16) | ((b[p + 3] & 255) << 24); p += 4; return v; }
        float f32() { return Float.intBitsToFloat(i32()); }
        String str() { int s = p; while (p < end && b[p] != 0) p++; if (p >= end) throw new RuntimeException("unterminated M3G string"); String r = new String(b, s, p - s); p++; return r; }
        int rgb() { int r = u8(), g = u8(), bl = u8(); return (r << 16) | (g << 8) | bl; }
        int rgba() { int r = u8(), g = u8(), bl = u8(), a = u8(); return (a << 24) | (r << 16) | (g << 8) | bl; }
    }
    private static Object3D[] load(byte[] d, int off, String base) throws IOException {
        for (int i = 0; i < 12; i++) if (d[off + i] != SIG[i]) throw new IOException("not an M3G file");
        int p = off + 12; int lim = d.length;
        if (p + 21 <= d.length && d[p] == 0 && d[p + 9] == 0) { int tf = (d[p + 17] & 255) | ((d[p + 18] & 255) << 8) | ((d[p + 19] & 255) << 16) | ((d[p + 20] & 255) << 24); if (tf > 12 && off + tf <= d.length) lim = off + tf; }   // header holds the file's total size: stop there (games pack several files in one array)
        Vector objs = new Vector(); Vector roots = new Vector(); objs.addElement(null); // 1-based
        Vector fix = new Vector(); // deferred reference resolution records: Object[]{obj, kind, int[]/data}
        while (p + 13 <= lim) {
            int comp = d[p] & 255; R h = new R(d, p + 1, lim); int total = h.i32(), ulen = h.i32();
            if (total < 13 || total > lim - p || ulen < 0) throw new IOException("bad M3G section");
            byte[] body; int bs, be;
            if (comp == 0) { body = d; bs = p + 9; be = p + total - 4; }
            else if (comp == 1) { body = Inflate.zlib(d, p + 9, p + total - 4, ulen); bs = 0; be = ulen; }
            else throw new IOException("unknown M3G compression scheme");
            if (be < bs) throw new IOException("bad M3G section bounds");
            int q = bs;
            while (q + 5 <= be) {
                int type = body[q] & 255; R t = new R(body, q + 1, be); int len = t.i32();
                if (len < 0 || len > be - (q + 5)) throw new IOException("bad M3G object length");
                int ds = q + 5, de = ds + len; q = de;
                R r = new R(body, ds, de); Object3D o = readObject(type, r, objs, base, fix, roots);
                objs.addElement(o);
            }
            p += total;
        }
        // resolve forward references (stored as int indices)
        for (int i = 0; i < fix.size(); i++) ((Runnable) fix.elementAt(i)).run();
        // roots: objects not referenced by another object (spec: all top-level objects); here: return all except header/ext refs that are scene roots
        for (int i = 1; i < objs.size(); i++) { Object3D o = (Object3D) objs.elementAt(i); if (o != null && !o.refd) roots.addElement(o); }
        Object3D[] out = new Object3D[roots.size()]; roots.copyInto(out); return out;
    }
    static Object3D ref(Vector objs, int i) { if (i <= 0 || i >= objs.size()) return null; Object3D o = (Object3D) objs.elementAt(i); if (o != null) o.refd = true; return o; }
    private static void obj3d(final Object3D o, R r, final Vector objs, Vector fix) {
        o.userID = r.i32(); int tc = r.i32(); final int[] ti = new int[tc]; for (int i = 0; i < tc; i++) ti[i] = r.i32();
        int up = r.i32(); for (int i = 0; i < up; i++) { r.i32(); int l = r.i32(); r.p += l; }
        if (tc > 0) fix.addElement(new Runnable() { public void run() { for (int i = 0; i < ti.length; i++) { Object3D t = ref(objs, ti[i]); if (t instanceof AnimationTrack) o.addAnimationTrack((AnimationTrack) t); } } });
    }
    private static void transformable(Transformable o, R r) {
        if (r.bool()) { o.tx = r.f32(); o.ty = r.f32(); o.tz = r.f32(); o.sx = r.f32(); o.sy = r.f32(); o.sz = r.f32(); o.oa = r.f32(); o.ox = r.f32(); o.oy = r.f32(); o.oz = r.f32(); }
        if (r.bool()) { float[] m = new float[16]; for (int i = 0; i < 16; i++) m[i] = r.f32(); o.tr.set(m); o.hasTr = true; }
    }
    private static void node(Node o, R r) { o.renderingEnable = r.bool(); o.pickingEnable = r.bool(); o.alphaFactor = (r.u8()) / 255f; o.scope = r.i32(); if (r.bool()) { r.u8(); r.u8(); r.i32(); r.i32(); } }
    private static Object3D readObject(int type, R r, final Vector objs, String base, Vector fix, Vector roots) throws IOException {
        Object3D res = null;
        switch (type) {
            case 0: { r.u8(); r.u8(); r.bool(); r.i32(); r.i32(); return null; }
            case 255: { String uri = r.str(); Image2D im = loadImage(uri, base); return im; }
            case 1: { AnimationController o = new AnimationController(); obj3d(o, r, objs, fix); o.speed = r.f32(); o.weight = r.f32(); o.start = r.i32(); o.end = r.i32(); o.refSeq = r.f32(); o.refWorld = r.i32(); res = o; break; }
            case 2: { final int ks = 0; int dummy; AnimationTrack tk = null;
                // need object3D header first, then refs; parse into temp holder
                final Object3D[] holder = new Object3D[1];
                int uid = r.i32(); int tc = r.i32(); for (int i = 0; i < tc; i++) r.i32(); int up = r.i32(); for (int i = 0; i < up; i++) { r.i32(); int l = r.i32(); r.p += l; }
                final int seqI = r.i32(), ctrI = r.i32(); final int prop = r.i32();
                KeyframeSequence seq = (KeyframeSequence) ref(objs, seqI);
                tk = new AnimationTrack(seq, prop); tk.userID = uid; tk.ctrl = (AnimationController) ref(objs, ctrI); res = tk; break; }
            case 3: { final Appearance o = new Appearance(); obj3d(o, r, objs, fix); o.layer = r.u8();
                o.comp = (CompositingMode) ref(objs, r.i32()); o.fog = (Fog) ref(objs, r.i32()); o.poly = (PolygonMode) ref(objs, r.i32()); o.mat = (Material) ref(objs, r.i32());
                int n = r.i32(); for (int i = 0; i < n; i++) { Object3D t = ref(objs, r.i32()); if (i < 4) o.tex[i] = (Texture2D) t; } res = o; break; }
            case 4: { Background o = new Background(); obj3d(o, r, objs, fix); o.color = r.rgba(); o.img = (Image2D) ref(objs, r.i32()); o.mx = r.u8(); o.my = r.u8(); o.cx = r.i32(); o.cy = r.i32(); o.cw = r.i32(); o.ch = r.i32(); o.dc = r.bool(); o.cc = r.bool(); res = o; break; }
            case 5: { Camera o = new Camera(); obj3d(o, r, objs, fix); transformable(o, r); node(o, r); int pt = r.u8();
                if (pt == Camera.GENERIC) { float[] m = new float[16]; for (int i = 0; i < 16; i++) m[i] = r.f32(); Transform tt = new Transform(); tt.set(m); o.setGeneric(tt); }
                else { float a = r.f32(), b = r.f32(), c = r.f32(), dd = r.f32(); if (pt == Camera.PERSPECTIVE) o.setPerspective(a, b, c, dd); else o.setParallel(a, b, c, dd); }
                res = o; break; }
            case 6: { CompositingMode o = new CompositingMode(); obj3d(o, r, objs, fix); o.dt = r.bool(); o.dw = r.bool(); o.cw = r.bool(); o.aw = r.bool(); o.blending = r.u8(); o.thr = r.u8() / 255f; o.dfac = r.f32(); o.dunits = r.f32(); res = o; break; }
            case 7: { Fog o = new Fog(); obj3d(o, r, objs, fix); o.color = r.rgb(); o.mode = r.u8(); if (o.mode == Fog.EXPONENTIAL) o.density = r.f32(); else { o.near = r.f32(); o.far = r.f32(); } res = o; break; }
            case 8: { PolygonMode o = new PolygonMode(); obj3d(o, r, objs, fix); o.cull = r.u8(); o.shade = r.u8(); o.wind = r.u8(); o.twoSided = r.bool(); o.localCam = r.bool(); o.persp = r.bool(); res = o; break; }
            case 9: { Group o = new Group(); obj3d(o, r, objs, fix); transformable(o, r); node(o, r); int n = r.i32(); for (int i = 0; i < n; i++) { Object3D c = ref(objs, r.i32()); if (c instanceof Node) o.addChild((Node) c); } res = o; break; }
            case 10: { int uid = r.i32(); int tc = r.i32(); for (int i = 0; i < tc; i++) r.i32(); int up = r.i32(); for (int i = 0; i < up; i++) { r.i32(); int l = r.i32(); r.p += l; }
                int fmt = r.u8(); boolean mut = r.bool(); int w = r.i32(), h = r.i32();
                Image2D o;
                if (!mut) { int pl = r.i32(); byte[] pal = new byte[pl]; System.arraycopy(r.b, r.p, pal, 0, pl); r.p += pl; int dl = r.i32(); byte[] px = new byte[dl]; System.arraycopy(r.b, r.p, px, 0, dl); r.p += dl;
                    o = pl > 0 ? new Image2D(fmt, w, h, px, pal) : new Image2D(fmt, w, h, px); }
                else { o = new Image2D(fmt, w, h); }
                o.userID = uid; res = o; break; }
            case 11: { TriangleStripArray o; int uid = r.i32(); int tc = r.i32(); for (int i = 0; i < tc; i++) r.i32(); int up = r.i32(); for (int i = 0; i < up; i++) { r.i32(); int l = r.i32(); r.p += l; }
                int enc = r.u8(); int first = 0; int[] idx = null;
                if (enc <= 2) first = enc == 0 ? r.i32() : enc == 1 ? r.u8() : r.u16();
                else { int n = r.i32(); idx = new int[n]; for (int i = 0; i < n; i++) idx[i] = enc == 128 ? r.i32() : enc == 129 ? r.u8() : r.u16(); }
                int ns = r.i32(); int[] sl = new int[ns]; for (int i = 0; i < ns; i++) sl[i] = r.i32();
                o = idx != null ? new TriangleStripArray(idx, sl) : new TriangleStripArray(first, sl); o.userID = uid; res = o; break; }
            case 12: { Light o = new Light(); obj3d(o, r, objs, fix); transformable(o, r); node(o, r); o.ac = r.f32(); o.al = r.f32(); o.aq = r.f32(); o.color = r.rgb(); o.mode = r.u8(); o.intensity = r.f32(); o.spotAngle = r.f32(); o.spotExp = r.f32(); res = o; break; }
            case 13: { Material o = new Material(); obj3d(o, r, objs, fix); o.amb = r.rgb(); o.dif = r.rgba(); o.emi = r.rgb(); o.spe = r.rgb(); o.shin = r.f32(); o.track = r.bool(); res = o; break; }
            case 14: case 15: { VertexBuffer vb; IndexBuffer[] ib; Appearance[] ap; Mesh o;
                // parse Object3D/Transformable/Node into temps (class not yet known for fields)
                int uid = r.i32(); int tc = r.i32(); int[] ti = new int[tc]; for (int i = 0; i < tc; i++) ti[i] = r.i32(); int up = r.i32(); for (int i = 0; i < up; i++) { r.i32(); int l = r.i32(); r.p += l; }
                Group tmp = new Group(); transformable(tmp, r); node(tmp, r);
                vb = (VertexBuffer) ref(objs, r.i32()); int ns = r.i32(); ib = new IndexBuffer[ns]; ap = new Appearance[ns];
                for (int i = 0; i < ns; i++) { ib[i] = (IndexBuffer) ref(objs, r.i32()); ap[i] = (Appearance) ref(objs, r.i32()); }
                if (type == 15) { int nt = r.i32(); VertexBuffer[] tg = new VertexBuffer[nt]; float[] w = new float[nt]; for (int i = 0; i < nt; i++) { tg[i] = (VertexBuffer) ref(objs, r.i32()); w[i] = r.f32(); }
                    MorphingMesh mm = new MorphingMesh(vb, tg, ib, ap); System.arraycopy(w, 0, mm.weights, 0, nt); o = mm; } else o = new Mesh(vb, ib, ap);
                o.userID = uid; o.tx = tmp.tx; o.ty = tmp.ty; o.tz = tmp.tz; o.sx = tmp.sx; o.sy = tmp.sy; o.sz = tmp.sz; o.oa = tmp.oa; o.ox = tmp.ox; o.oy = tmp.oy; o.oz = tmp.oz; o.tr.set(tmp.tr); o.hasTr = tmp.hasTr;
                o.renderingEnable = tmp.renderingEnable; o.pickingEnable = tmp.pickingEnable; o.alphaFactor = tmp.alphaFactor; o.scope = tmp.scope;
                final Mesh fo = o; final int[] fti = ti; if (tc > 0) fix.addElement(new Runnable() { public void run() { for (int i = 0; i < fti.length; i++) { Object3D t = ref(objs, fti[i]); if (t instanceof AnimationTrack) fo.addAnimationTrack((AnimationTrack) t); } } });
                res = o; break; }
            case 17: { Texture2D o; int uid = r.i32(); int tc = r.i32(); int[] ti = new int[tc]; for (int i = 0; i < tc; i++) ti[i] = r.i32(); int up = r.i32(); for (int i = 0; i < up; i++) { r.i32(); int l = r.i32(); r.p += l; }
                Group tmp = new Group(); transformable(tmp, r); Image2D im = (Image2D) ref(objs, r.i32()); o = new Texture2D(im); o.userID = uid;
                o.tx = tmp.tx; o.ty = tmp.ty; o.tz = tmp.tz; o.sx = tmp.sx; o.sy = tmp.sy; o.sz = tmp.sz; o.oa = tmp.oa; o.ox = tmp.ox; o.oy = tmp.oy; o.oz = tmp.oz; o.tr.set(tmp.tr); o.hasTr = tmp.hasTr;
                o.bc = r.rgb(); o.blend = r.u8(); o.wrapS = r.u8(); o.wrapT = r.u8(); o.lf = r.u8(); o.if_ = r.u8(); res = o; break; }
            case 18: { int uid = r.i32(); int tc = r.i32(); for (int i = 0; i < tc; i++) r.i32(); int up = r.i32(); for (int i = 0; i < up; i++) { r.i32(); int l = r.i32(); r.p += l; }
                Group tmp = new Group(); transformable(tmp, r); node(tmp, r); Image2D im = (Image2D) ref(objs, r.i32()); Appearance ap = (Appearance) ref(objs, r.i32()); boolean sc = r.bool(); int cx = r.i32(), cy = r.i32(), cw = r.i32(), ch = r.i32();
                Sprite3D o = new Sprite3D(sc, im, ap); o.userID = uid; o.cx = cx; o.cy = cy; o.cw = cw; o.ch = ch; o.tx = tmp.tx; o.ty = tmp.ty; o.tz = tmp.tz; o.sx = tmp.sx; o.sy = tmp.sy; o.sz = tmp.sz; o.oa = tmp.oa; o.ox = tmp.ox; o.oy = tmp.oy; o.oz = tmp.oz; o.tr.set(tmp.tr); o.hasTr = tmp.hasTr; o.renderingEnable = tmp.renderingEnable; o.alphaFactor = tmp.alphaFactor; o.scope = tmp.scope; res = o; break; }
            case 19: { int uid = r.i32(); int tc = r.i32(); for (int i = 0; i < tc; i++) r.i32(); int up = r.i32(); for (int i = 0; i < up; i++) { r.i32(); int l = r.i32(); r.p += l; }
                int interp = r.u8(), rep = r.u8(), enc = r.u8(); int dur = r.i32(), vf = r.i32(), vl = r.i32(), nc = r.i32(), nk = r.i32();
                KeyframeSequence o = new KeyframeSequence(nk, nc, interp); o.userID = uid; o.duration = dur; o.repeat = rep; o.vf = vf; o.vl = vl;
                float[] bias = null, scale = null; if (enc != 0) { bias = new float[nc]; scale = new float[nc]; for (int i = 0; i < nc; i++) bias[i] = r.f32(); for (int i = 0; i < nc; i++) scale[i] = r.f32(); }
                for (int k = 0; k < nk; k++) { o.times[k] = r.i32(); for (int c = 0; c < nc; c++) { if (enc == 0) o.vals[k][c] = r.f32(); else if (enc == 1) o.vals[k][c] = (r.u8()) * scale[c] / 255f + bias[c]; else o.vals[k][c] = (r.u16()) * scale[c] / 65535f + bias[c]; } }
                res = o; break; }
            case 20: { int uid = r.i32(); int tc = r.i32(); for (int i = 0; i < tc; i++) r.i32(); int up = r.i32(); for (int i = 0; i < up; i++) { r.i32(); int l = r.i32(); r.p += l; }
                int cs = r.u8(), nc = r.u8(), enc = r.u8(), n = r.u16(); VertexArray o = new VertexArray(n, nc, cs); o.userID = uid;
                if (cs == 1) { byte[] v = new byte[n * nc]; for (int i = 0; i < n * nc; i++) v[i] = (byte) r.u8(); o.b = v; if (enc == 1) deltaFix(o); }
                else { short[] v = new short[n * nc]; for (int i = 0; i < n * nc; i++) v[i] = (short) r.u16(); o.s = v; if (enc == 1) deltaFix(o); }
                res = o; break; }
            case 21: { VertexBuffer o = new VertexBuffer(); obj3d(o, r, objs, fix); o.defCol = r.rgba(); VertexArray pos = (VertexArray) ref(objs, r.i32()); float b0 = r.f32(), b1 = r.f32(), b2 = r.f32(), sc = r.f32();
                VertexArray nrm = (VertexArray) ref(objs, r.i32()); VertexArray col = (VertexArray) ref(objs, r.i32()); int nt = r.i32();
                o.pos = pos; o.scale = sc; o.bias[0] = b0; o.bias[1] = b1; o.bias[2] = b2; o.nrm = nrm; o.col = col;
                for (int i = 0; i < nt; i++) { VertexArray ta = (VertexArray) ref(objs, r.i32()); float c0 = r.f32(), c1 = r.f32(), c2 = r.f32(), cs = r.f32(); if (i < 4) o.setTexCoords(i, ta, cs, new float[] { c0, c1, c2 }); }
                res = o; break; }
            case 22: { World o = new World(); obj3d(o, r, objs, fix); transformable(o, r); node(o, r); int n = r.i32(); for (int i = 0; i < n; i++) { Object3D c = ref(objs, r.i32()); if (c instanceof Node) o.addChild((Node) c); } Camera cam = (Camera) ref(objs, r.i32()); if (cam != null) o.cam = cam; o.bg = (Background) ref(objs, r.i32()); res = o; break; }
            default: throw new IOException("unsupported M3G object type " + type);
        }
        return res;
    }
    private static void deltaFix(VertexArray o) {
        int nc = o.nc;
        if (o.cs == 1) { for (int i = nc; i < o.b.length; i++) o.b[i] = (byte) (o.b[i] + o.b[i - nc]); }
        else { for (int i = nc; i < o.s.length; i++) o.s[i] = (short) (o.s[i] + o.s[i - nc]); }
    }
    private static Image2D loadImage(String uri, String base) throws IOException {
        String name = uri.startsWith("/") ? uri : base + uri;
        InputStream in = Loader.class.getResourceAsStream(name);
        if (in == null) throw new IOException("image not found: " + name);
        Image im = Image.createImage(in); in.close();
        boolean al = M3GBridge.alpha(im) != null;
        return new Image2D(al ? Image2D.RGBA : Image2D.RGB, im);
    }
}
