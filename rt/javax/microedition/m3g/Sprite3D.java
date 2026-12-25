package javax.microedition.m3g;
public class Sprite3D extends Node {
    short[] tcs;
    boolean scaled; Image2D img; Appearance ap; int cx, cy, cw, ch; Texture2D tex; Appearance sap; Image2D pimg;
    public Sprite3D(boolean scaled, Image2D image, Appearance a) {
        if (image == null || a == null) throw new NullPointerException();
        this.scaled = scaled; setImage(image); ap = a;
    }
    public boolean isScaled() { return scaled; }
    public void setAppearance(Appearance a) { if (a == null) throw new NullPointerException(); ap = a; sap = null; }
    public Appearance getAppearance() { return ap; }
    public void setImage(Image2D i) { if (i == null) throw new NullPointerException(); img = i; cx = 0; cy = 0; cw = i.w; ch = i.h; tex = null; sap = null; tcs = null; pimg = null; }
    public Image2D getImage() { return img; }
    public void setCrop(int x, int y, int w, int h) { tcs = null; cx = x; cy = y; cw = w; ch = h; }
    public int getCropX() { return cx; } public int getCropY() { return cy; } public int getCropWidth() { return cw; } public int getCropHeight() { return ch; }
    Object3D[] refs() { return new Object3D[] { ap }; }
    public Object3D duplicate() { Sprite3D s = new Sprite3D(scaled, img, ap); s.copyBase(this); s.tx = tx; s.ty = ty; s.tz = tz; s.sx = sx; s.sy = sy; s.sz = sz; s.oa = oa; s.ox = ox; s.oy = oy; s.oz = oz; s.tr.set(tr); s.hasTr = hasTr; s.renderingEnable = renderingEnable; s.alphaFactor = alphaFactor; s.scope = scope; s.cx = cx; s.cy = cy; s.cw = cw; s.ch = ch; return s; }
}
