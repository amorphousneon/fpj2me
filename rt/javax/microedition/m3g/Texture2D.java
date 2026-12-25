package javax.microedition.m3g;
public class Texture2D extends Transformable {
    int ctver = -1; boolean ctUse; float[] ctm = new float[6];
    public static final int FILTER_BASE_LEVEL = 208, FILTER_LINEAR = 209, FILTER_NEAREST = 210, FUNC_ADD = 224, FUNC_BLEND = 225, FUNC_DECAL = 226, FUNC_MODULATE = 227, FUNC_REPLACE = 228, WRAP_CLAMP = 240, WRAP_REPEAT = 241;
    Image2D img; int blend = FUNC_MODULATE, wrapS = WRAP_REPEAT, wrapT = WRAP_REPEAT, lf = FILTER_BASE_LEVEL, if_ = FILTER_NEAREST, bc; byte[] comb; Image2D combMask;
    public Texture2D(Image2D image) { setImage(image); }
    private Texture2D() { }
    static Texture2D forSprite(Image2D image) { Texture2D t = new Texture2D(); t.img = image; return t; }
    public Object3D duplicate() { Texture2D t = new Texture2D(img); t.copyBase(this); t.tx = tx; t.ty = ty; t.tz = tz; t.sx = sx; t.sy = sy; t.sz = sz; t.oa = oa; t.ox = ox; t.oy = oy; t.oz = oz; t.tr.set(tr); t.hasTr = hasTr; t.blend = blend; t.wrapS = wrapS; t.wrapT = wrapT; t.lf = lf; t.if_ = if_; t.bc = bc; return t; }
    Object3D[] refs() { return new Object3D[] { img }; }
    public void setImage(Image2D image) {
        if (image == null) throw new NullPointerException();
        int w = image.getWidth(), h = image.getHeight();
        if ((w & (w - 1)) != 0 || (h & (h - 1)) != 0 || w > 1024 || h > 1024) throw new IllegalArgumentException();
        img = image;
    }
    public Image2D getImage() { return img; }
    public void setFiltering(int level, int image) { lf = level; if_ = image; }
    public void setWrapping(int s, int t) { if (s < 240 || s > 241 || t < 240 || t > 241) throw new IllegalArgumentException(); wrapS = s; wrapT = t; }
    public int getWrappingS() { return wrapS; }
    public int getWrappingT() { return wrapT; }
    public int getLevelFilter() { return lf; }
    public int getImageFilter() { return if_; }
    public void setBlending(int f) { if (f < 224 || f > 228) throw new IllegalArgumentException(); blend = f; }
    public int getBlending() { return blend; }
    public void setBlendColor(int rgb) { bc = rgb & 0xffffff; }
    public int getBlendColor() { return bc; }
}
