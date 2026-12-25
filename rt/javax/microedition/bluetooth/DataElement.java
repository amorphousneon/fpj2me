package javax.bluetooth;
public class DataElement { public static final int NULL = 0, U_INT_1 = 8, U_INT_2 = 9, U_INT_4 = 10, U_INT_8 = 11, U_INT_16 = 12, INT_1 = 16, INT_2 = 17, INT_4 = 18, INT_8 = 19, INT_16 = 20, URL = 64, UUID = 24, BOOL = 40, STRING = 32, DATSEQ = 48, DATALT = 56;
    private int type; private long v; private Object o;
    public DataElement(int t) { type = t; } public DataElement(boolean b) { type = BOOL; v = b ? 1 : 0; } public DataElement(int t, long x) { type = t; v = x; } public DataElement(int t, Object x) { type = t; o = x; }
    public void addElement(DataElement e) {} public int getDataType() { return type; } public long getLong() { return v; } public Object getValue() { return o; } }
