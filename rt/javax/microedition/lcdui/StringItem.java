package javax.microedition.lcdui;
public class StringItem extends Item {
    private String text;
    public StringItem(String label, String text) { super(label); this.text = text; }
    public StringItem(String label, String text, int mode) { super(label); this.text = text; }
    public String getText() { return text; } public void setText(String t) { text = t; }
    public void setFont(Font f) {} public Font getFont() { return Font.getDefaultFont(); }
    int height(Graphics g, int w) { return (label != null ? Screen.F.getHeight() : 0) + (text != null ? Screen.F.getHeight() * 3 : 0); }
    void paintItem(Graphics g, int y, int w, boolean sel) {
        g.setColor(0); if (label != null) { g.drawString(label, 2, y, Graphics.TOP | Graphics.LEFT); y += Screen.F.getHeight(); }
        if (text != null) TextWrap.draw(g, Screen.F, text, 2, y, w - 4, Screen.F.getHeight() * 3);
    }
}
