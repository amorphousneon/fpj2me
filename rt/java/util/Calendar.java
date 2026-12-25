package java.util;
public class Calendar {
    public static final int ERA = 0, YEAR = 1, MONTH = 2, WEEK_OF_YEAR = 3, WEEK_OF_MONTH = 4, DATE = 5, DAY_OF_MONTH = 5, DAY_OF_YEAR = 6, DAY_OF_WEEK = 7, DAY_OF_WEEK_IN_MONTH = 8, AM_PM = 9, HOUR = 10, HOUR_OF_DAY = 11, MINUTE = 12, SECOND = 13, MILLISECOND = 14, ZONE_OFFSET = 15, DST_OFFSET = 16;
    public static final int SUNDAY = 1, MONDAY = 2, TUESDAY = 3, WEDNESDAY = 4, THURSDAY = 5, FRIDAY = 6, SATURDAY = 7;
    public static final int JANUARY = 0, FEBRUARY = 1, MARCH = 2, APRIL = 3, MAY = 4, JUNE = 5, JULY = 6, AUGUST = 7, SEPTEMBER = 8, OCTOBER = 9, NOVEMBER = 10, DECEMBER = 11, AM = 0, PM = 1;
    private long time; private int[] f = new int[17]; private boolean dirty; private TimeZone tz;
    protected Calendar() { setTimeInMillis(System.currentTimeMillis()); }
    public static Calendar getInstance() { return new Calendar(); }
    public static Calendar getInstance(TimeZone z) { Calendar c = new Calendar(); c.tz = z; if (z != null) c.f[ZONE_OFFSET] = z.getRawOffset(); return c; }
    public final Date getTime() { if (dirty) recompute(); return new Date(time); }
    public final void setTime(Date d) { setTimeInMillis(d.getTime()); }
    protected long getTimeInMillis() { if (dirty) recompute(); return time; }
    protected void setTimeInMillis(long ms) {
        time = ms; dirty = false;
        long adj = ms + f[ZONE_OFFSET] + f[DST_OFFSET];
        long days = adj / 86400000L, rem = adj % 86400000L; if (rem < 0) { rem += 86400000L; days--; }
        f[MILLISECOND] = (int) (rem % 1000); rem /= 1000; f[SECOND] = (int) (rem % 60); rem /= 60; f[MINUTE] = (int) (rem % 60); f[HOUR_OF_DAY] = (int) (rem / 60);
        f[HOUR] = f[HOUR_OF_DAY] % 12; f[AM_PM] = f[HOUR_OF_DAY] >= 12 ? PM : AM;
        f[DAY_OF_WEEK] = (int) (((days + 4) % 7 + 7) % 7) + 1;
        long z = days + 719468; long era = (z >= 0 ? z : z - 146096) / 146097; long doe = z - era * 146097;
        long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; long y = yoe + era * 400; long doy = doe - (365 * yoe + yoe / 4 - yoe / 100); long mp = (5 * doy + 2) / 153;
        int d = (int) (doy - (153 * mp + 2) / 5 + 1); int m = (int) (mp < 10 ? mp + 3 : mp - 9); if (m <= 2) y++;
        f[YEAR] = (int) y; f[MONTH] = m - 1; f[DATE] = d;
    }
    public final int get(int field) { if (dirty) recompute(); return f[field]; }
    public final void set(int field, int v) { f[field] = v; dirty = true; }
    public final void set(int y, int mo, int d, int h, int mi, int s) { f[YEAR] = y; f[MONTH] = mo; f[DATE] = d; f[HOUR_OF_DAY] = h; f[MINUTE] = mi; f[SECOND] = s; dirty = true; recompute(); }
    private void recompute() {
        long y = f[YEAR], m = f[MONTH] + 1, d = f[DATE]; if (m <= 2) y--;
        long era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400, doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        long days = era * 146097 + doe - 719468;
        setTimeInMillis(days * 86400000L + f[HOUR_OF_DAY] * 3600000L + f[MINUTE] * 60000L + f[SECOND] * 1000L + f[MILLISECOND] - f[ZONE_OFFSET] - f[DST_OFFSET]);
    }
}
