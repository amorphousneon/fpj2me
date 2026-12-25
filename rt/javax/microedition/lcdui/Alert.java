package javax.microedition.lcdui;
public class Alert extends Screen {
    public static final int FOREVER = -2;
    public static final Command DISMISS_COMMAND = new Command("OK", Command.OK, 0);
    private String text; private Image image; private AlertType type; private int timeout = 3000; long shownAt; Displayable next;
    public Alert(String title) { this(title, null, null, null); }
    public Alert(String title, String text, Image image, AlertType type) { this.title = title; this.text = text; this.image = image; this.type = type; }
    public String getString() { return text; } public void setString(String s) { text = s; }
    public Image getImage() { return image; } public void setImage(Image i) { image = i; }
    public AlertType getType() { return type; } public void setType(AlertType t) { type = t; }
    public int getTimeout() { return timeout; } public void setTimeout(int t) { timeout = t; }
    public int getDefaultTimeout() { return 3000; }
    public void setIndicator(Gauge g) {}
    void shown() { shownAt = System.currentTimeMillis(); }
    void dismiss() { if (display != null && display.current == this) { Displayable n = next != null ? next : null; if (n != null) display.setCurrent(n); } }
    void tick() { if (timeout != FOREVER && System.currentTimeMillis() - shownAt >= timeout) dismiss(); }
    void keyEvent(int code, boolean down) { if (down) { if (listener != null && commands.size() > 0 && (code == -6 || code == -7)) softKey(code, down); else dismiss(); } }
    void paintTo(Image buf) {
        Graphics g = buf.getGraphics(); drawFrame(g, title);
        g.setColor(0); int y = F.getHeight() + 8, w = Gfx.lcdW();
        if (image != null) { g.drawImage(image, w / 2, y, Graphics.HCENTER | Graphics.TOP); y += image.getHeight() + 4; }
        if (text != null) TextWrap.draw(g, F, text, 4, y, w - 8, Gfx.lcdH() - y - F.getHeight() - 4);
    }
}
