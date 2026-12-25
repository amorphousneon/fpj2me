package javax.microedition.m3g;
public class Background extends Object3D {
    public static final int BORDER = 32, REPEAT = 33;
    int color; boolean cc = true, dc = true; Image2D img; int mx = BORDER, my = BORDER, cx, cy, cw, ch;
    public Background() {}
    public void setColor(int argb) { color = argb; }
    public int getColor() { return color; }
    public void setColorClearEnable(boolean b) { cc = b; }
    public boolean isColorClearEnabled() { return cc; }
    public void setDepthClearEnable(boolean b) { dc = b; }
    public boolean isDepthClearEnabled() { return dc; }
    public void setImage(Image2D i) { img = i; }
    public Image2D getImage() { return img; }
    public void setImageMode(int x, int y) { if (x < 32 || x > 33 || y < 32 || y > 33) throw new IllegalArgumentException(); mx = x; my = y; }
    public int getImageModeX() { return mx; }
    public int getImageModeY() { return my; }
    public void setCrop(int x, int y, int w, int h) { if (w < 0 || h < 0) throw new IllegalArgumentException(); cx = x; cy = y; cw = w; ch = h; }
    public int getCropX() { return cx; } public int getCropY() { return cy; } public int getCropWidth() { return cw; } public int getCropHeight() { return ch; }
}
