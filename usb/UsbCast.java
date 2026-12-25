import javax.microedition.midlet.*;
import javax.microedition.lcdui.*;
import javax.microedition.io.*;
import com.nokia.mid.ui.*;
import java.io.*;

/**
 * UsbCast — live 128x160 USB screen receiver MIDlet for fpj2me.
 * Protocol ("FPJ2"):
 *   host -> phone: "FPJ2" | u16le w=128 | u16le h=160 | u8 flags
 *     flags=0: 40960 B LE-RGB565 full frame
 *     flags=1: u16le rx | u16le ry | u16le rw | u16le rh | rw*rh*2 B LE-RGB565 dirty rect
 *   phone -> host: 'R' ready, 'K' frame displayed, 'Q' exit (RSOFT)
 */
public class UsbCast extends MIDlet {
    private CastCanvas scr;

    protected void startApp() {
        if (scr == null) {
            scr = new CastCanvas(this);
            Display.getDisplay(this).setCurrent(scr);
            scr.start();
        }
    }
    protected void pauseApp() {}
    protected void destroyApp(boolean u) { if (scr != null) scr.stop(); }

    static final class CastCanvas extends Canvas implements Runnable {
        private static final int W = 128, H = 160, PAYLOAD = W * H * 2;
        private final MIDlet owner;
        private final byte[] buf = new byte[17 + PAYLOAD];
        private final Image img = Image.createImage(W, H);
        private final Graphics g = img.getGraphics();
        private final DirectGraphics dg = DirectUtils.getDirectGraphics(g);
        private volatile boolean closed;
        private volatile boolean hasFrame;
        private StreamConnection conn;
        private InputStream in;
        private OutputStream out;

        CastCanvas(MIDlet m) {
            this.owner = m;
            setFullScreenMode(true);
        }

        void start() {
            Thread t = new Thread(this);
            t.start();
        }

        void stop() {
            closed = true;
            try { if (in != null) in.close(); } catch (Exception e) {}
            try { if (conn != null) conn.close(); } catch (Exception e) {}
        }

        protected void keyPressed(int keyCode) {
            if (keyCode == -7 || keyCode == -6) stop();
        }

        protected void paint(Graphics gr) {
            int cw = getWidth(), ch = getHeight();
            gr.setColor(0x000000);
            gr.fillRect(0, 0, cw, ch);
            if (!hasFrame) {
                gr.setColor(0xFFFFFF);
                gr.drawString("USB CAST", cw / 2, ch / 2 - 10, Graphics.HCENTER | Graphics.TOP);
                gr.drawString("WAITING FOR USB", cw / 2, ch / 2 + 4, Graphics.HCENTER | Graphics.TOP);
                return;
            }
            synchronized (img) {
                gr.drawImage(img, 0, 0, Graphics.TOP | Graphics.LEFT);
            }
        }

        private int readN(int off, int len) throws IOException {
            int got = 0;
            while (got < len && !closed) {
                int n = in.read(buf, off + got, len - got);
                if (n < 0) return -1;
                got += n;
            }
            return closed ? -1 : got;
        }

        private boolean syncMagic(int st) throws IOException {
            while (!closed) {
                int b = in.read();
                if (b < 0) return false;
                if (st == 0) st = (b == 'F') ? 1 : 0;
                else if (st == 1) st = (b == 'P') ? 2 : (b == 'F' ? 1 : 0);
                else if (st == 2) st = (b == 'J') ? 3 : (b == 'F' ? 1 : 0);
                else {
                    if (b == '2') return true;
                    st = (b == 'F') ? 1 : 0;
                }
            }
            return false;
        }

        private boolean readHeader() throws IOException {
            if (readN(0, 9) < 0) return false;
            if (buf[0] == 'F' && buf[1] == 'P' && buf[2] == 'J' && buf[3] == '2')
                return true;
            /* Lost sync: scan forward from the buffered bytes, carrying partial match into stream */
            int st = 0;
            for (int i = 0; i < 9; i++) {
                int b = buf[i] & 0xff;
                if (st == 0) st = (b == 'F') ? 1 : 0;
                else if (st == 1) st = (b == 'P') ? 2 : (b == 'F' ? 1 : 0);
                else if (st == 2) st = (b == 'J') ? 3 : (b == 'F' ? 1 : 0);
                else {
                    if (b == '2') {
                        int rem = 8 - i;
                        if (rem > 0) System.arraycopy(buf, i + 1, buf, 4, rem);
                        return readN(4 + rem, 5 - rem) >= 0;
                    }
                    st = (b == 'F') ? 1 : 0;
                }
            }
            if (!syncMagic(st)) return false;
            return readN(4, 5) >= 0;
        }

        public void run() {
            repaint();
            serviceRepaints();
            try {
                conn = (StreamConnection) Connector.open("comm:usb");
                if (closed) return;
                in = conn.openInputStream();
                out = conn.openOutputStream();
                if (closed) return;
                out.write('R');
                out.flush();
                boolean synced = false;
                while (!closed) {
                    if (synced) {
                        if (!readHeader()) break;
                    } else {
                        if (!syncMagic(0)) break;
                        if (readN(4, 5) < 0) break;
                        synced = true;
                    }
                    int fw = (buf[4] & 0xff) | ((buf[5] & 0xff) << 8);
                    int fh = (buf[6] & 0xff) | ((buf[7] & 0xff) << 8);
                    int flags = buf[8] & 0xff;
                    if (fw != W || fh != H) { synced = false; continue; }
                    if (flags == 1) {
                        if (readN(9, 8) < 0) break;
                        int rx = (buf[9] & 0xff) | ((buf[10] & 0xff) << 8);
                        int ry = (buf[11] & 0xff) | ((buf[12] & 0xff) << 8);
                        int rw = (buf[13] & 0xff) | ((buf[14] & 0xff) << 8);
                        int rh = (buf[15] & 0xff) | ((buf[16] & 0xff) << 8);
                        if (rw <= 0 || rh <= 0 || rx < 0 || ry < 0 || rx + rw > W || ry + rh > H) {
                            synced = false;
                            continue;
                        }
                        if (readN(17, rw * rh * 2) < 0) break;
                        synchronized (img) {
                            dg.drawPixels(buf, null, 17, rw, rx, ry, rw, rh, 0, DirectGraphics.TYPE_USHORT_565_RGB);
                        }
                    } else {
                        if (flags != 0) { synced = false; continue; }
                        if (readN(9, PAYLOAD) < 0) break;
                        synchronized (img) {
                            dg.drawPixels(buf, null, 9, W, 0, 0, W, H, 0, DirectGraphics.TYPE_USHORT_565_RGB);
                        }
                    }
                    hasFrame = true;
                    repaint();
                    serviceRepaints();
                    out.write('K');
                    out.flush();
                }
                if (closed && out != null) {
                    try { out.write('Q'); out.flush(); } catch (Exception e) {}
                }
            } catch (Exception e) {
            } finally {
                try { if (in != null) in.close(); } catch (Exception e) {}
                try { if (out != null) out.close(); } catch (Exception e) {}
                try { if (conn != null) conn.close(); } catch (Exception e) {}
                owner.notifyDestroyed();
            }
        }
    }
}
