package javax.microedition.lcdui;
final class TextWrap {
    static int draw(Graphics g, Font f, String s, int x, int y, int w, int maxH) {
        int lh = f.getHeight(), n = s.length(), i = 0, yy = y;
        while (i < n && yy - y < maxH) {
            int e = i, lastSp = -1;
            while (e < n) {
                char c = s.charAt(e);
                if (c == '\n') break;
                if (f.substringWidth(s, i, e + 1 - i) > w) break;
                if (c == ' ') lastSp = e;
                e++;
            }
            int end = e;
            if (e < n && s.charAt(e) != '\n') { if (lastSp > i) end = lastSp; else if (e == i) end = i + 1; }
            g.drawSubstring(s, i, end - i, x, yy, Graphics.TOP | Graphics.LEFT);
            yy += lh;
            i = end; if (i < n && (s.charAt(i) == ' ' || s.charAt(i) == '\n')) i++;
        }
        return yy - y;
    }
}
