package de.smartcaravan.cockpit;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.View;

/** Eine oder zwei Messreihen als Linie; Luecken (NaN) bleiben Luecken. */
final class ChartView extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private double[][] series = new double[0][];
    private double low, high;

    ChartView(Context context) {
        super(context);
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
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(Ui.dp(getContext(), 1));
        paint.setColor(getContext().getColor(R.color.line));
        for (int i = 0; i < 3; i++) {
            float y = pad + (h - 2 * pad) * i / 2;
            canvas.drawLine(0, y, w, y, paint);
        }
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
