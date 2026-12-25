package javax.microedition.midlet;
import java.io.*;
import java.util.*;
/** fpj2me entry point: runs MIDlet-N from manifest, with RFC-822 unfolding and .jad override. */
public class Launcher {
    private static void parseProps(String text, boolean allowEq) {
        Vector lines = new Vector();
        int i = 0;
        while (i < text.length()) {
            int e = text.indexOf('\n', i); if (e < 0) e = text.length();
            String ln = text.substring(i, e);
            if (ln.endsWith("\r")) ln = ln.substring(0, ln.length() - 1);
            if (ln.startsWith(" ") && lines.size() > 0)
                lines.setElementAt(((String) lines.lastElement()) + ln.substring(1), lines.size() - 1);
            else
                lines.addElement(ln);
            i = e + 1;
        }
        for (int k = 0; k < lines.size(); k++) {
            String ln = (String) lines.elementAt(k);
            int c = ln.indexOf(':');
            if (allowEq) {
                int d = ln.indexOf('=');
                if (c < 0 || (d >= 0 && d < c)) c = d;
            }
            if (c > 0) MIDlet.putProp(ln.substring(0, c).trim(), ln.substring(c + 1).trim());
        }
    }
    public static void main(String[] args) throws Exception {
        int which = 1;
        if (args.length > 0) which = Integer.parseInt(args[0]);
        InputStream in = new Object().getClass().getResourceAsStream("/META-INF/MANIFEST.MF");
        if (in != null) {
            byte[] b = new byte[in.available()]; int n = 0;
            while (n < b.length) { int c = in.read(b, n, b.length - n); if (c < 0) break; n += c; }
            parseProps(new String(b, 0, n), false);
        }
        if (args.length > 1) parseProps(args[1], true);
        String ent = MIDlet.current == null ? (String) MIDlet.propsLower.get("midlet-" + which) : null;
        if (ent == null) ent = (String) MIDlet.props.get("MIDlet-" + which);
        if (ent == null) ent = (String) MIDlet.propsLower.get("midlet-" + which);
        if (ent == null) { System.out.println("No MIDlet-" + which + " in manifest"); return; }
        int c1 = ent.lastIndexOf(',');
        String cn = ent.substring(c1 + 1).trim();
        System.out.println("Starting MIDlet " + cn);
        Class k = Class.forName(cn); Object o = k.alloc0(); k.ctor0(o);
        MIDlet m = (MIDlet) o;
        m.start0();
        for (;;) { try { Thread.sleep(1000); } catch (InterruptedException e) {} }
    }
}
