package javax.microedition.lcdui;
public abstract class Screen extends Displayable {
    Screen() {}
    static final Font F = Font.getDefaultFont();
    void drawFrame(Graphics g, String title) {
        int w = Gfx.lcdW(), h = Gfx.lcdH(), fh = F.getHeight() + 2;
        g.setColor(0xffffff); g.fillRect(0, 0, w, h);
        g.setColor(0x203080); g.fillRect(0, 0, w, fh);
        g.setColor(0xffffff); g.setFont(F); if (title != null) g.drawString(title, 2, 1, Graphics.TOP | Graphics.LEFT);
        g.setColor(0x203080); g.fillRect(0, h - fh, w, fh);
        g.setColor(0xffffff);
        if (commands.size() == 0 && this instanceof List && ((List) this).type == List.IMPLICIT) g.drawString("Select", 2, h - fh + 1, Graphics.TOP | Graphics.LEFT);
        if (commands.size() > 0) g.drawString(label((Command) commands.elementAt(0)), 2, h - fh + 1, Graphics.TOP | Graphics.LEFT);
        if (commands.size() > 1) g.drawString(label((Command) commands.elementAt(1)), w - 2, h - fh + 1, Graphics.TOP | Graphics.RIGHT);
    }
    /* a command without a label still gets a name on the soft key bar */
    static String label(Command c) {
        String l = c.getLabel();
        if (l.length() > 0) return l;
        if (c == List.SELECT_COMMAND) return "Select";
        switch (c.getCommandType()) { case Command.BACK: return "Back"; case Command.CANCEL: return "Cancel"; case Command.OK: return "OK"; case Command.HELP: return "Help"; case Command.STOP: return "Stop"; case Command.EXIT: return "Exit"; default: return "Menu"; }
    }
    boolean softKey(int code, boolean down) {
        if (code == -6 || code == -7) { if (down) { int i = code == -6 ? 0 : 1; if (i < commands.size()) fire((Command) commands.elementAt(i)); } return true; }
        return false;
    }
}
