import java.io.*;
public class T12_res {
    public static void main(String[] a) throws Exception {
        for (int k = 0; k < a.length; k++) {
            InputStream in = new T12_res().getClass().getResourceAsStream("/" + a[k]);
            if (in == null) { System.out.println(a[k] + " MISSING"); continue; }
            byte[] b = new byte[4096]; int n, len = 0; long sum = 0;
            while ((n = in.read(b, 0, b.length)) > 0) { for (int i = 0; i < n; i++) sum = sum * 31 + (b[i] & 0xff); len += n; }
            System.out.println(a[k] + " " + len + " " + sum);
        }
    }
}
