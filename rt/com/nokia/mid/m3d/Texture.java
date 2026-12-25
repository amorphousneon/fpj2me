package com.nokia.mid.m3d;
import javax.microedition.lcdui.Image;
/** Nokia M3D texture: target, format and a source image (decoded to ARGB). */
public class Texture {
    int w, h; int[] argb;
    public Texture(int target, int format, Image img) {
        w = img.getWidth(); h = img.getHeight();
        argb = new int[w * h];
        img.getRGB(argb, 0, w, 0, 0, w, h);
        if (format == 0x8040) for (int i = 0; i < argb.length; i++) argb[i] ^= 0xffffff;   // GL_LUMINANCE8: the game's note art is shown inverted (matches J2ME Loader)
    }
}
