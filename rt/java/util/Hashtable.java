package java.util;
public class Hashtable {
    private static class Entry { int hash; Object key, value; Entry next; }
    private Entry[] table;
    private int count, threshold;
    public Hashtable() { this(11); }
    public Hashtable(int cap) { if (cap < 0) throw new IllegalArgumentException(); if (cap == 0) cap = 1; table = new Entry[cap]; threshold = (int) (cap * 0.75f); }
    public synchronized int size() { return count; }
    public synchronized boolean isEmpty() { return count == 0; }
    public synchronized Object get(Object key) {
        int h = key.hashCode();
        for (Entry e = table[(h & 0x7fffffff) % table.length]; e != null; e = e.next)
            if (e.hash == h && e.key.equals(key)) return e.value;
        return null;
    }
    public synchronized boolean containsKey(Object key) {
        int h = key.hashCode();
        for (Entry e = table[(h & 0x7fffffff) % table.length]; e != null; e = e.next)
            if (e.hash == h && e.key.equals(key)) return true;
        return false;
    }
    public synchronized boolean contains(Object v) {
        if (v == null) throw new NullPointerException();
        for (int i = table.length; i-- > 0; )
            for (Entry e = table[i]; e != null; e = e.next) if (e.value.equals(v)) return true;
        return false;
    }
    protected void rehash() {
        int oldCap = table.length;
        Entry[] old = table;
        int newCap = oldCap * 2 + 1;
        Entry[] nt = new Entry[newCap];
        threshold = (int) (newCap * 0.75f);
        table = nt;
        for (int i = oldCap; i-- > 0; ) {
            for (Entry e = old[i]; e != null; ) {
                Entry n = e; e = e.next;
                int idx = (n.hash & 0x7fffffff) % newCap;
                n.next = nt[idx]; nt[idx] = n;
            }
        }
    }
    public synchronized Object put(Object key, Object value) {
        if (value == null) throw new NullPointerException();
        int h = key.hashCode();
        int idx = (h & 0x7fffffff) % table.length;
        for (Entry e = table[idx]; e != null; e = e.next)
            if (e.hash == h && e.key.equals(key)) { Object o = e.value; e.value = value; return o; }
        if (count >= threshold) { rehash(); idx = (h & 0x7fffffff) % table.length; }
        Entry e = new Entry();
        e.hash = h; e.key = key; e.value = value; e.next = table[idx];
        table[idx] = e; count++;
        return null;
    }
    public synchronized Object remove(Object key) {
        int h = key.hashCode();
        int idx = (h & 0x7fffffff) % table.length;
        for (Entry e = table[idx], prev = null; e != null; prev = e, e = e.next) {
            if (e.hash == h && e.key.equals(key)) {
                if (prev != null) prev.next = e.next; else table[idx] = e.next;
                count--;
                return e.value;
            }
        }
        return null;
    }
    public synchronized void clear() { for (int i = table.length; --i >= 0; ) table[i] = null; count = 0; }
    private Enumeration enumerate(final boolean keys) {
        return new Enumeration() {
            int index = table.length;
            Entry entry = null;
            public boolean hasMoreElements() {
                while (entry == null && index > 0) entry = table[--index];
                return entry != null;
            }
            public Object nextElement() {
                while (entry == null && index > 0) entry = table[--index];
                if (entry == null) throw new NoSuchElementException("Hashtable Enumeration");
                Entry e = entry; entry = e.next;
                return keys ? e.key : e.value;
            }
        };
    }
    public synchronized Enumeration keys() { return enumerate(true); }
    public synchronized Enumeration elements() { return enumerate(false); }
}
