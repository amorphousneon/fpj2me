public class T04_str {
    public static void main(String[] args) {
        String s = "Hello, World";
        System.out.println(s.length() + " " + s.charAt(4) + " " + s.indexOf('o') + " " + s.indexOf("World") + " " + s.lastIndexOf('o'));
        System.out.println(s.substring(7) + "|" + s.substring(0, 5) + "|" + s.toUpperCase() + "|" + s.toLowerCase());
        System.out.println(s.replace('l', 'L') + " " + s.startsWith("Hell") + " " + s.endsWith("ld") + " " + s.contains("lo, W"));
        System.out.println("  trim me  ".trim() + "|" + "a".concat("b") + "|" + "abc".compareTo("abd") + " " + "b".compareTo("a") + " " + "abc".compareTo("ab"));
        StringBuffer sb = new StringBuffer();
        for (int i = 0; i < 10; i++) sb.append(i).append(',');
        sb.setLength(sb.length() - 1);
        System.out.println(sb + " " + sb.length());
        sb.insert(0, "[").append(']').reverse();
        System.out.println(sb.toString());
        StringBuilder b2 = new StringBuilder("xyz");
        b2.append(1.5f).append(2.25).append(true).append('c').append(99L).append((Object) null);
        System.out.println(b2);
        System.out.println(Integer.parseInt("-1234") + Integer.parseInt("77") + " " + Integer.toString(255, 16) + " " + Integer.toHexString(-1) + " " + Integer.toBinaryString(10) + " " + Integer.toOctalString(64));
        System.out.println(Long.parseLong("9876543210") + " " + Long.toString(-99L) + " " + Long.toHexString(255L));
        System.out.println(Character.isDigit('5') + " " + Character.isLetter('x') + " " + Character.toUpperCase('q') + " " + Character.digit('f', 16) + " " + Character.isWhitespace(' '));
        String key = "two";
        switch (key) { case "one": System.out.println(1); break; case "two": System.out.println(2); break; default: System.out.println(0); }
        String a = new String("same"), b = "same";
        System.out.println((a == b) + " " + a.equals(b) + " " + (a.intern() == b) + " " + a.hashCode());
        char[] cs = s.toCharArray();
        java.util.Random unused = null;
        int vowels = 0; for (char c : cs) if ("aeiou".indexOf(c) >= 0) vowels++;
        System.out.println(vowels);
        String multi = "a,b,,c";
        int commas = 0, idx = -1; while ((idx = multi.indexOf(',', idx + 1)) >= 0) commas++;
        System.out.println(commas);
        System.out.println("ünï©ode ✓ " + "ünï©ode".length());
        System.out.println(String.valueOf(3.0) + String.valueOf((Object) null) + String.valueOf(new char[] { 'o', 'k' }) + String.valueOf(true));
        byte[] bytes = "héllo".getBytes();
        System.out.println(bytes.length + " " + new String(bytes));
        System.out.println(Boolean.valueOf("TRUE") + " " + new Integer(5).equals(new Integer(5)) + " " + new Integer(5).hashCode());
        Object o = "str"; System.out.println(o);
        String n = null; System.out.println("null concat: " + n);
    }
}
