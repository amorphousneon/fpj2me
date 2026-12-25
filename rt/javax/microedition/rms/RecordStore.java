package javax.microedition.rms;
import java.io.*;
import java.util.*;
public class RecordStore {
    public static final int AUTHMODE_PRIVATE = 0, AUTHMODE_ANY = 1;
    private static Hashtable open = new Hashtable();
    private static Vector storeNames = new Vector();
    private String name; private Vector ids = new Vector(); private Vector data = new Vector(); private int nextId = 1, version, openCount; private boolean isOpen; private Vector listeners = new Vector();
    private RecordStore(String n) { name = n; }
    private static String file(String n) {
        final char[] HEX = "0123456789ABCDEF".toCharArray();
        StringBuffer b = new StringBuffer();
        for (int i = 0; i < n.length(); i++) {
            char c = n.charAt(i);
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') b.append(c);
            else { b.append('_'); b.append(HEX[(c >> 4) & 15]); b.append(HEX[c & 15]); }
        }
        return b.toString();
    }
    public static RecordStore openRecordStore(String name, boolean create) throws RecordStoreException {
        if (name == null || name.length() == 0 || name.length() > 32) throw new IllegalArgumentException();
        synchronized (open) {
            RecordStore s = (RecordStore) open.get(name);
            if (s == null) {
                byte[] raw = Fs.read(file(name));
                if (raw == null && !create) throw new RecordStoreNotFoundException(name);
                s = new RecordStore(name);
                if (raw != null) s.load(raw); else s.save();
                open.put(name, s);
                if (!storeNames.contains(name)) storeNames.addElement(name);
            }
            synchronized (s) { s.openCount++; s.isOpen = true; }
            return s;
        }
    }
    public static RecordStore openRecordStore(String name, boolean create, int mode, boolean writable) throws RecordStoreException { return openRecordStore(name, create); }
    public static RecordStore openRecordStore(String name, String vendor, String suite) throws RecordStoreException { return openRecordStore(name, false); }
    private void load(byte[] raw) {
        try {
            DataInputStream in = new DataInputStream(new ByteArrayInputStream(raw));
            nextId = in.readInt(); version = in.readInt(); int n = in.readInt();
            if (nextId < 1 || n < 0 || n > 100000) throw new IOException("corrupt header");
            for (int i = 0; i < n; i++) {
                int id = in.readInt(); int len = in.readInt();
                if (len < 0 || len > raw.length) throw new IOException("corrupt record");
                byte[] b = new byte[len]; in.readFully(b); ids.addElement(new Integer(id)); data.addElement(b);
                if (id >= nextId) nextId = id + 1;
            }
        } catch (IOException e) { ids.removeAllElements(); data.removeAllElements(); nextId = 1; version = 0; }
    }
    private void save() throws RecordStoreException {
        try {
            ByteArrayOutputStream bo = new ByteArrayOutputStream(); DataOutputStream o = new DataOutputStream(bo);
            o.writeInt(nextId); o.writeInt(version); o.writeInt(ids.size());
            for (int i = 0; i < ids.size(); i++) { byte[] b = (byte[]) data.elementAt(i); o.writeInt(((Integer) ids.elementAt(i)).intValue()); o.writeInt(b.length); o.write(b, 0, b.length); }
            if (!Fs.write(file(name), bo.toByteArray())) throw new RecordStoreFullException("write failed: " + name);
        } catch (IOException e) {
            throw new RecordStoreException("save failed: " + e);
        }
    }
    public void closeRecordStore() throws RecordStoreException {
        synchronized (open) {
            synchronized (this) {
                check();
                if (--openCount <= 0) { isOpen = false; open.remove(name); listeners.removeAllElements(); }
            }
        }
    }
    public static void deleteRecordStore(String name) throws RecordStoreException {
        if (name == null || name.length() == 0) throw new RecordStoreNotFoundException();
        synchronized (open) {
            RecordStore s = (RecordStore) open.get(name);
            if (s != null && s.openCount > 0) throw new RecordStoreException("store is open");
            if (!Fs.exists(file(name))) throw new RecordStoreNotFoundException(name);
            Fs.delete(file(name));
            storeNames.removeElement(name);
        }
    }
    public static String[] listRecordStores() {
        synchronized (open) {
            Vector live = new Vector();
            for (int i = 0; i < storeNames.size(); i++) {
                String nm = (String) storeNames.elementAt(i);
                if (open.get(nm) != null || Fs.exists(file(nm))) live.addElement(nm);
            }
            if (live.size() == 0) return null;
            String[] r = new String[live.size()];
            for (int i = 0; i < r.length; i++) r[i] = (String) live.elementAt(i);
            return r;
        }
    }
    private void check() throws RecordStoreNotOpenException { if (!isOpen) throw new RecordStoreNotOpenException(); }
    private int index(int id) throws InvalidRecordIDException { for (int i = 0; i < ids.size(); i++) if (((Integer) ids.elementAt(i)).intValue() == id) return i; throw new InvalidRecordIDException("" + id); }
    public synchronized String getName() throws RecordStoreNotOpenException { check(); return name; }
    public synchronized int getVersion() throws RecordStoreNotOpenException { check(); return version; }
    public synchronized long getLastModified() throws RecordStoreNotOpenException { check(); return 0; }
    public synchronized int getNumRecords() throws RecordStoreNotOpenException { check(); return ids.size(); }
    public synchronized int getSize() throws RecordStoreNotOpenException { check(); int n = 0; for (int i = 0; i < data.size(); i++) n += ((byte[]) data.elementAt(i)).length; return n; }
    public synchronized int getSizeAvailable() throws RecordStoreNotOpenException { check(); return 1 << 20; }
    public synchronized int getNextRecordID() throws RecordStoreException { check(); return nextId; }
    public synchronized int addRecord(byte[] d, int off, int len) throws RecordStoreException {
        check();
        if (len < 0) throw new ArrayIndexOutOfBoundsException();
        if (len > 0 && d == null) throw new NullPointerException();
        if (d != null && (off < 0 || len > d.length - off)) throw new ArrayIndexOutOfBoundsException();
        byte[] b = new byte[len]; if (d != null && len > 0) System.arraycopy(d, off, b, 0, len);
        int id = nextId++; ids.addElement(new Integer(id)); data.addElement(b); version++;
        try { save(); } catch (RecordStoreException e) { ids.removeElementAt(ids.size() - 1); data.removeElementAt(data.size() - 1); nextId--; version--; throw e; }
        for (int i = 0; i < listeners.size(); i++) ((RecordListener) listeners.elementAt(i)).recordAdded(this, id);
        return id;
    }
    public synchronized void deleteRecord(int id) throws RecordStoreException {
        check(); int i = index(id); Object oid = ids.elementAt(i), ob = data.elementAt(i);
        ids.removeElementAt(i); data.removeElementAt(i); version++;
        try { save(); } catch (RecordStoreException e) { ids.insertElementAt(oid, i); data.insertElementAt(ob, i); version--; throw e; }
        for (int k = 0; k < listeners.size(); k++) ((RecordListener) listeners.elementAt(k)).recordDeleted(this, id);
    }
    public synchronized int getRecordSize(int id) throws RecordStoreException { check(); return ((byte[]) data.elementAt(index(id))).length; }
    public synchronized int getRecord(int id, byte[] buf, int off) throws RecordStoreException {
        check();
        if (buf == null) throw new NullPointerException();
        byte[] b = (byte[]) data.elementAt(index(id));
        if (off < 0 || off > buf.length || buf.length - off < b.length) throw new ArrayIndexOutOfBoundsException();
        System.arraycopy(b, 0, buf, off, b.length); return b.length;
    }
    public synchronized byte[] getRecord(int id) throws RecordStoreException { check(); byte[] b = (byte[]) data.elementAt(index(id)); byte[] r = new byte[b.length]; System.arraycopy(b, 0, r, 0, b.length); return r; }
    public synchronized void setRecord(int id, byte[] d, int off, int len) throws RecordStoreException {
        check();
        if (len < 0) throw new ArrayIndexOutOfBoundsException();
        if (len > 0 && d == null) throw new NullPointerException();
        if (d != null && (off < 0 || len > d.length - off)) throw new ArrayIndexOutOfBoundsException();
        int i = index(id); byte[] old = (byte[]) data.elementAt(i); byte[] b = new byte[len]; if (d != null && len > 0) System.arraycopy(d, off, b, 0, len);
        data.setElementAt(b, i); version++;
        try { save(); } catch (RecordStoreException e) { data.setElementAt(old, i); version--; throw e; }
        for (int k = 0; k < listeners.size(); k++) ((RecordListener) listeners.elementAt(k)).recordChanged(this, id);
    }
    public synchronized void addRecordListener(RecordListener l) { if (!listeners.contains(l)) listeners.addElement(l); }
    public synchronized void removeRecordListener(RecordListener l) { listeners.removeElement(l); }
    public synchronized RecordEnumeration enumerateRecords(RecordFilter f, RecordComparator c, boolean keep) throws RecordStoreNotOpenException {
        check(); Vector sel = new Vector();
        for (int i = 0; i < ids.size(); i++) {
            byte[] b = (byte[]) data.elementAt(i);
            byte[] copy = new byte[b.length]; System.arraycopy(b, 0, copy, 0, b.length);
            if (f == null || f.matches(copy)) sel.addElement(new Object[] { ids.elementAt(i), copy });
        }
        if (c != null) for (int i = 1; i < sel.size(); i++) { Object[] x = (Object[]) sel.elementAt(i); int j = i - 1; while (j >= 0 && c.compare((byte[]) ((Object[]) sel.elementAt(j))[1], (byte[]) x[1]) > 0) { sel.setElementAt(sel.elementAt(j), j + 1); j--; } sel.setElementAt(x, j + 1); }
        return new Enum(this, sel);
    }
    static class Enum implements RecordEnumeration {
        RecordStore st; Vector sel; int pos = 0;
        Enum(RecordStore s, Vector v) { st = s; sel = v; }
        public int numRecords() { return sel.size(); }
        public byte[] nextRecord() throws RecordStoreException {
            if (pos >= sel.size()) throw new InvalidRecordIDException();
            byte[] r = st.getRecord(((Integer) ((Object[]) sel.elementAt(pos))[0]).intValue());
            pos++;
            return r;
        }
        public int nextRecordId() throws RecordStoreException { if (pos >= sel.size()) throw new InvalidRecordIDException(); return ((Integer) ((Object[]) sel.elementAt(pos++))[0]).intValue(); }
        public byte[] previousRecord() throws RecordStoreException {
            if (pos <= 0) throw new InvalidRecordIDException();
            byte[] r = st.getRecord(((Integer) ((Object[]) sel.elementAt(pos - 1))[0]).intValue());
            pos--;
            return r;
        }
        public int previousRecordId() throws RecordStoreException { if (pos <= 0) throw new InvalidRecordIDException(); return ((Integer) ((Object[]) sel.elementAt(--pos))[0]).intValue(); }
        public boolean hasNextElement() { return pos < sel.size(); } public boolean hasPreviousElement() { return pos > 0; }
        public void reset() { pos = 0; } public void rebuild() {} public void keepUpdated(boolean k) {} public boolean isKeptUpdated() { return false; } public void destroy() {}
    }
}
