package javax.microedition.lcdui;
import java.util.Vector;
public abstract class Displayable {
    Display display; String title; Vector commands = new Vector(); CommandListener listener; Ticker ticker;
    Displayable() {}
    public void setTitle(String t) { title = t; repaintMe(); }
    public String getTitle() { return title; }
    public void setTicker(Ticker t) { ticker = t; }
    public Ticker getTicker() { return ticker; }
    public boolean isShown() { return display != null && display.current == this; }
    public void addCommand(Command c) {
        if (c == null) throw new NullPointerException();
        if (commands.contains(c)) return;
        int i = 0; while (i < commands.size() && ((Command) commands.elementAt(i)).getPriority() <= c.getPriority()) i++;
        commands.insertElementAt(c, i); repaintMe();
    }
    public void removeCommand(Command c) { commands.removeElement(c); repaintMe(); }
    public void setCommandListener(CommandListener l) { listener = l; }
    public int getWidth() { return Gfx.screenW(); }
    public int getHeight() { return Gfx.screenH(); }
    void repaintMe() { if (display != null) display.dirty = true; }
    void shown() {}
    void hidden() {}
    void fire(Command c) { if (listener != null && c != null) listener.commandAction(c, this); }
    // returns true if consumed
    abstract void keyEvent(int code, boolean down);
    abstract void paintTo(Image buf);
    void tick() {}
}
