package javax.microedition.lcdui;
public abstract class Item {
    public static final int LAYOUT_DEFAULT = 0, LAYOUT_LEFT = 1, LAYOUT_RIGHT = 2, LAYOUT_CENTER = 3, LAYOUT_TOP = 16, LAYOUT_BOTTOM = 32, LAYOUT_VCENTER = 48, LAYOUT_NEWLINE_BEFORE = 256, LAYOUT_NEWLINE_AFTER = 512, LAYOUT_SHRINK = 1024, LAYOUT_EXPAND = 2048, LAYOUT_VSHRINK = 4096, LAYOUT_VEXPAND = 8192, LAYOUT_2 = 16384;
    public static final int PLAIN = 0, HYPERLINK = 1, BUTTON = 2;
    String label; int layout; Command def; ItemCommandListener icl;
    Item(String l) { label = l; }
    public void setLabel(String l) { label = l; } public String getLabel() { return label; }
    public void setLayout(int l) { layout = l; } public int getLayout() { return layout; }
    public void addCommand(Command c) {} public void removeCommand(Command c) {}
    public void setItemCommandListener(ItemCommandListener l) { icl = l; }
    public void setDefaultCommand(Command c) { def = c; }
    public void setPreferredSize(int w, int h) {} public void notifyStateChanged() {}
    abstract int height(Graphics g, int w);
    abstract void paintItem(Graphics g, int y, int w, boolean sel);
}
