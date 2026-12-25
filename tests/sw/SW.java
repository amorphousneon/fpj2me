import javax.microedition.lcdui.*;
public class SW {
    public static void main(String[] a) {
        Image[] im = new Image[40];
        for (int i = 0; i < 40; i++) {
            int[] rgb = new int[100*100];
            for (int k = 0; k < rgb.length; k++) rgb[k] = ((k % 7 == 0 && i % 2 == 0) ? 0x80000000 : 0xff000000) | (((k * 31 + i * 977) & 0xffffff));
            im[i] = Image.createRGBImage(rgb, 100, 100, true);
        }
        Image dst = Image.createImage(100, 100);
        Graphics g = dst.getGraphics();
        long sum = 0;
        for (int r = 0; r < 3; r++) for (int i = 0; i < 40; i++) {
            g.drawImage(im[(i * 7 + r) % 40], 0, 0, Graphics.TOP | Graphics.LEFT);
            int[] o = new int[100*100]; dst.getRGB(o, 0, 100, 0, 0, 100, 100);
            for (int k = 0; k < o.length; k += 13) sum = sum * 31 + o[k];
        }
        System.out.println("sum " + sum);
    }
}
