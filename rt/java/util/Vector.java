package java.util;
public class Vector {
    protected Object[] elementData;
    protected int elementCount;
    public Vector() { this(10); }
    protected int capacityIncrement;
    public Vector(int cap) { if (cap < 0) throw new IllegalArgumentException(); elementData = new Object[cap < 1 ? 1 : cap]; }
    public Vector(int cap, int inc) { this(cap); capacityIncrement = inc; }
    public synchronized int capacity() { return elementData.length; }
    public synchronized void ensureCapacity(int n) { grow(n); }
    public synchronized void trimToSize() {
        if (elementCount < elementData.length) { Object[] a = new Object[elementCount < 1 ? 1 : elementCount]; System.arraycopy(elementData, 0, a, 0, elementCount); elementData = a; }
    }
    public synchronized void setSize(int n) {
        if (n < 0) throw new ArrayIndexOutOfBoundsException("" + n);
        if (n > elementCount) grow(n); else for (int i = n; i < elementCount; i++) elementData[i] = null;
        elementCount = n;
    }
    public synchronized int indexOf(Object o, int from) {
        for (int i = from < 0 ? 0 : from; i < elementCount; i++) if (o == null ? elementData[i] == null : o.equals(elementData[i])) return i;
        return -1;
    }
    public synchronized int lastIndexOf(Object o, int from) {
        for (int i = from >= elementCount ? elementCount - 1 : from; i >= 0; i--) if (o == null ? elementData[i] == null : o.equals(elementData[i])) return i;
        return -1;
    }
    public synchronized int lastIndexOf(Object o) { return lastIndexOf(o, elementCount - 1); }
    private void grow(int min) {
        if (min > elementData.length) {
            int n = capacityIncrement > 0 ? elementData.length + capacityIncrement : elementData.length * 2;
            if (n < min) n = min;
            Object[] a = new Object[n];
            System.arraycopy(elementData, 0, a, 0, elementCount);
            elementData = a;
        }
    }
    public native int size();
    public synchronized boolean isEmpty() { return elementCount == 0; }
    public synchronized void addElement(Object o) { grow(elementCount + 1); elementData[elementCount++] = o; }
    public boolean add(Object o) { addElement(o); return true; }
    public native Object elementAt(int i);
    public Object get(int i) { return elementAt(i); }
    public synchronized void setElementAt(Object o, int i) {
        if (i >= elementCount || i < 0) throw new ArrayIndexOutOfBoundsException(i + " >= " + elementCount);
        elementData[i] = o;
    }
    public synchronized Object set(int i, Object o) {
        if (i >= elementCount || i < 0) throw new ArrayIndexOutOfBoundsException(i + " >= " + elementCount);
        Object old = elementData[i]; elementData[i] = o; return old;
    }
    public synchronized void insertElementAt(Object o, int i) {
        if (i > elementCount || i < 0) throw new ArrayIndexOutOfBoundsException(i + " > " + elementCount);
        grow(elementCount + 1);
        System.arraycopy(elementData, i, elementData, i + 1, elementCount - i);
        elementData[i] = o; elementCount++;
    }
    public synchronized void removeElementAt(int i) {
        if (i >= elementCount || i < 0) throw new ArrayIndexOutOfBoundsException(i + " >= " + elementCount);
        System.arraycopy(elementData, i + 1, elementData, i, elementCount - i - 1);
        elementData[--elementCount] = null;
    }
    public synchronized Object remove(int i) {
        if (i >= elementCount || i < 0) throw new ArrayIndexOutOfBoundsException(i + " >= " + elementCount);
        Object o = elementData[i]; removeElementAt(i); return o;
    }
    public synchronized boolean removeElement(Object o) {
        int i = indexOf(o);
        if (i >= 0) { removeElementAt(i); return true; }
        return false;
    }
    public boolean remove(Object o) { return removeElement(o); }
    public synchronized void removeAllElements() { for (int i = 0; i < elementCount; i++) elementData[i] = null; elementCount = 0; }
    public void clear() { removeAllElements(); }
    public synchronized int indexOf(Object o) {
        for (int i = 0; i < elementCount; i++) if (o == null ? elementData[i] == null : o.equals(elementData[i])) return i;
        return -1;
    }
    public boolean contains(Object o) { return indexOf(o) >= 0; }
    public synchronized Object firstElement() { if (elementCount == 0) throw new NoSuchElementException(); return elementData[0]; }
    public synchronized Object lastElement() { if (elementCount == 0) throw new NoSuchElementException(); return elementData[elementCount - 1]; }
    public synchronized void copyInto(Object[] a) { System.arraycopy(elementData, 0, a, 0, elementCount); }
    public Enumeration elements() {
        return new Enumeration() {
            int i = 0;
            public boolean hasMoreElements() { return i < elementCount; }
            public Object nextElement() { if (i >= elementCount) throw new NoSuchElementException("Vector Enumeration"); return elementData[i++]; }
        };
    }
    public synchronized String toString() {
        StringBuffer sb = new StringBuffer();
        sb.append('[');
        for (int i = 0; i < elementCount; i++) { if (i > 0) sb.append(", "); sb.append(elementData[i]); }
        sb.append(']');
        return sb.toString();
    }
}
