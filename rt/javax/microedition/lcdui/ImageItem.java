package javax.microedition.lcdui;
public class ImageItem extends Item {
    public static final int LAYOUT_DEFAULT = 0, LAYOUT_LEFT = 1, LAYOUT_RIGHT = 2, LAYOUT_CENTER = 3, LAYOUT_NEWLINE_BEFORE = 256, LAYOUT_NEWLINE_AFTER = 512;
    private Image img; private String alt;
    public ImageItem(String label, Image img, int layout, String alt) { super(label); this.img = img; this.alt = alt; this.layout = layout; }
    public Image getImage() { return img; } public void setImage(Image i) { img = i; }
    public String getAltText() { return alt; } public void setAltText(String a) { alt = a; }
    int height(Graphics g, int w) { return img == null ? 0 : img.getHeight() + 2; }
    void paintItem(Graphics g, int y, int w, boolean sel) { if (img != null) g.drawImage(img, w / 2, y, Graphics.HCENTER | Graphics.TOP); }
}
