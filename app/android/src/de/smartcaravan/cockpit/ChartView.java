package de.smartcaravan.cockpit;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.util.TypedValue;
import android.view.View;

import java.text.SimpleDateFormat;
import java.util.Calendar;

/** Eine oder zwei Messreihen als Linie; Luecken (NaN) bleiben Luecken. */
final class ChartView extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private double[][] series = new double[0][];
    private double low, high;
    /** Zeit der ersten und letzten Messung in Sekunden; 0, solange das Display keine Uhr hat. */
    private long from, to;
    private boolean week;

    ChartView(Context context) {
        super(context);
    }

    void time(long first, long last, boolean days) {
        boolean known = first > 1_700_000_000L && last > first;
        from = known ? first : 0;
        to = known ? last : 0;
        week = days;
    }

    /** Senkrechte Linien zu vollen Uhrzeiten (alle 6 Stunden) oder zu jedem Tagesbeginn. */
    private void scale(Canvas canvas, float w, float bottom, float pad) {
        Calendar tick = Calendar.getInstance();
        tick.setTimeInMillis(from * 1000);
        tick.set(Calendar.MINUTE, 0);
        tick.set(Calendar.SECOND, 0);
        tick.set(Calendar.MILLISECOND, 0);
        tick.set(Calendar.HOUR_OF_DAY, week ? 0 : tick.get(Calendar.HOUR_OF_DAY) / 6 * 6);
        SimpleDateFormat format = new SimpleDateFormat(week ? "EE" : "HH:mm", L.locale());
        Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
        text.setColor(getContext().getColor(R.color.muted));
        text.setTextSize(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, 12,
                getResources().getDisplayMetrics()));
        float taken = 0;
        for (; tick.getTimeInMillis() / 1000 <= to; tick.add(week ? Calendar.DATE : Calendar.HOUR_OF_DAY, week ? 1 : 6)) {
            long at = tick.getTimeInMillis() / 1000;
            if (at < from) continue;
            float x = pad + (w - 2 * pad) * (at - from) / (to - from);
            canvas.drawLine(x, pad, x, bottom, paint);
            String label = format.format(tick.getTime());
            float width = text.measureText(label);
            float left = Math.max(0, Math.min(w - width, x - width / 2));
            if (left < taken) continue;   // bei grosser Schrift nicht uebereinander
            canvas.drawText(label, left, getHeight() - text.descent(), text);
            taken = left + width + Ui.dp(getContext(), 8);
        }
    }

    void show(String description, double[]... values) {
        series = values;
        low = Double.MAX_VALUE;
        high = -Double.MAX_VALUE;
        for (double[] row : values) {
            for (double v : row) {
                if (Double.isNaN(v)) continue;
                low = Math.min(low, v);
                high = Math.max(high, v);
            }
        }
        setContentDescription(description);
        invalidate();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        float w = getWidth(), h = getHeight(), pad = Ui.dp(getContext(), 6);
        // Unter der Zeichnung Platz fuer die Uhrzeiten.
        if (from > 0) h -= TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, 20, getResources().getDisplayMetrics());
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(Ui.dp(getContext(), 1));
        paint.setColor(getContext().getColor(R.color.line));
        for (int i = 0; i < 3; i++) {
            float y = pad + (h - 2 * pad) * i / 2;
            canvas.drawLine(0, y, w, y, paint);
        }
        if (from > 0) scale(canvas, w, h - pad, pad);
        if (low > high) return;
        // Eine flache Reihe liegt in der Mitte statt am Rand.
        double span = high - low < 0.5 ? 1 : high - low;
        double base = high - low < 0.5 ? low - 0.5 : low;
        paint.setStrokeWidth(Ui.dp(getContext(), 2) + 1);
        paint.setStrokeJoin(Paint.Join.ROUND);
        paint.setStrokeCap(Paint.Cap.ROUND);
        for (int s = 0; s < series.length; s++) {
            double[] row = series[s];
            Path path = new Path();
            boolean open = false;
            for (int i = 0; i < row.length; i++) {
                if (Double.isNaN(row[i])) {
                    open = false;
                    continue;
                }
                float x = row.length < 2 ? w / 2 : pad + (w - 2 * pad) * i / (row.length - 1);
                float y = (float) (h - pad - (h - 2 * pad) * (row[i] - base) / span);
                if (open) path.lineTo(x, y);
                else path.moveTo(x, y);
                path.rLineTo(0.01f, 0);
                open = true;
            }
            paint.setColor(getContext().getColor(s == 0 ? R.color.tint_text : R.color.warn));
            canvas.drawPath(path, paint);
        }
    }
}
